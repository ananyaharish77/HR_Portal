/* routes.c - sockets, request parsing, static files and the JSON API endpoints.
 * Single-threaded: one request at a time, so the heap and hash need no locking. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <signal.h>

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET sock_t;
  #define CLOSESOCK(s) closesocket(s)
  #define SOCK_BAD INVALID_SOCKET
#else
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <sys/select.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  typedef int sock_t;
  #define CLOSESOCK(s) close(s)
  #define SOCK_BAD (-1)
#endif
#ifndef MSG_NOSIGNAL
  #define MSG_NOSIGNAL 0
#endif

#include "routes.h"
#include "config.h"
#include "auth.h"
#include "json_out.h"
#include "persistence.h"
#include "scenarios.h"
#include "scoring.h"
#include "ticket_service.h"
#include "validators.h"

#define REQ_BUF 65536

typedef struct {
    char method[8];
    char path[256];
    char query[256];
    char token[128];
    char *body;
    int  bodyLen;
} Request;

typedef struct { Role role; char userID[MAX_ID_LEN]; char name[MAX_NAME_LEN]; } Who;

/* ---------- small helpers ---------- */

static int ciNcmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int x = tolower((unsigned char)a[i]), y = tolower((unsigned char)b[i]);
        if (x != y) return x - y;
        if (!x) return 0;
    }
    return 0;
}

static int headerValue(const char *h, const char *name, char *out, size_t size) {
    size_t nl = strlen(name);
    const char *p = strstr(h, "\r\n");
    while (p) {
        p += 2;
        if (*p == '\r' || *p == '\0') break;
        if (ciNcmp(p, name, nl) == 0 && p[nl] == ':') {
            size_t n = 0;
            p += nl + 1;
            while (*p == ' ') p++;
            while (p[n] && p[n] != '\r' && n < size - 1) { out[n] = p[n]; n++; }
            out[n] = '\0';
            return 1;
        }
        p = strstr(p, "\r\n");
    }
    return 0;
}

static int hexVal(char c) { return isdigit((unsigned char)c) ? c - '0' : (tolower((unsigned char)c) - 'a' + 10); }

static int queryParam(const char *q, const char *key, char *out, size_t size) {
    size_t kl = strlen(key);
    const char *p = q;
    out[0] = '\0';
    while (*p) {
        if (strncmp(p, key, kl) == 0 && p[kl] == '=') {
            size_t n = 0;
            for (p += kl + 1; *p && *p != '&' && n < size - 1; p++) {
                if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
                    out[n++] = (char)(hexVal(p[1]) * 16 + hexVal(p[2])); p += 2;
                } else out[n++] = *p == '+' ? ' ' : *p;
            }
            out[n] = '\0';
            return 1;
        }
        while (*p && *p != '&') p++;
        if (*p == '&') p++;
    }
    return 0;
}

/* ---------- socket I/O ---------- */

static int readRequest(sock_t s, char *buf, int cap, Request *rq) {
    int total = 0, headEnd = -1, contentLen = 0;
    char tmp[64], auth[128];
    memset(rq, 0, sizeof *rq);
    while (total < cap - 1) {
        fd_set rf;
        struct timeval tv;
        FD_ZERO(&rf); FD_SET(s, &rf);
        tv.tv_sec = total ? 2 : 0; tv.tv_usec = total ? 0 : 500000;   /* drop idle browser pre-connects quickly */
        if (select((int)s + 1, &rf, NULL, NULL, &tv) <= 0) return 0;
        int n = recv(s, buf + total, cap - 1 - total, 0);
        if (n <= 0) return 0;
        total += n;
        buf[total] = '\0';
        char *he = strstr(buf, "\r\n\r\n");
        if (he) { headEnd = (int)(he - buf) + 4; break; }
    }
    if (headEnd < 0) return 0;
    char target[256];
    if (sscanf(buf, "%7s %255s", rq->method, target) != 2) return 0;
    char *qm = strchr(target, '?');
    if (qm) { *qm = '\0'; snprintf(rq->query, sizeof rq->query, "%s", qm + 1); }
    snprintf(rq->path, sizeof rq->path, "%s", target);
    if (headerValue(buf, "Content-Length", tmp, sizeof tmp)) contentLen = atoi(tmp);
    if (headerValue(buf, "Authorization", auth, sizeof auth) && strncmp(auth, "Bearer ", 7) == 0)
        snprintf(rq->token, sizeof rq->token, "%s", auth + 7);
    if (contentLen < 0 || headEnd + contentLen >= cap) return 0;
    while (total < headEnd + contentLen) {
        fd_set rf;
        struct timeval tv = { 2, 0 };
        FD_ZERO(&rf); FD_SET(s, &rf);
        if (select((int)s + 1, &rf, NULL, NULL, &tv) <= 0) return 0;
        int n = recv(s, buf + total, cap - 1 - total, 0);
        if (n <= 0) return 0;
        total += n;
    }
    buf[headEnd + contentLen] = '\0';
    rq->body = buf + headEnd;
    rq->bodyLen = contentLen;
    return 1;
}

static const char *statusText(int c) {
    switch (c) {
        case 200: return "OK"; case 204: return "No Content"; case 400: return "Bad Request";
        case 401: return "Unauthorized"; case 403: return "Forbidden"; case 404: return "Not Found";
        case 405: return "Method Not Allowed"; case 409: return "Conflict"; default: return "Internal Server Error";
    }
}

static void sendAll(sock_t s, const char *d, size_t n) {
    while (n) {
        int k = send(s, d, (int)n, MSG_NOSIGNAL);
        if (k <= 0) return;
        d += k; n -= (size_t)k;
    }
}

static void sendResp(sock_t s, int code, const char *ctype, const char *body, size_t len) {
    char head[320];
    int hl = snprintf(head, sizeof head,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
        code, statusText(code), ctype, (unsigned long)len);
    sendAll(s, head, (size_t)hl);
    if (len) sendAll(s, body, len);
}

static void sendJson(sock_t s, int code, JsonBuf *b) {
    sendResp(s, code, "application/json; charset=utf-8", b->buf ? b->buf : "{}", b->buf ? b->len : 2);
}

static void sendErr(sock_t s, ErrorCode e) {
    JsonBuf b; jbInit(&b); jbError(&b, e); sendJson(s, errorHttpStatus(e), &b); jbFree(&b);
}

static void sendMsg(sock_t s, int status, const char *code, const char *msg) {
    JsonBuf b; jbInit(&b);
    jbAppend(&b, "{\"ok\":false,\"code\":"); jbString(&b, code);
    jbAppend(&b, ",\"message\":"); jbString(&b, msg); jbAppend(&b, "}");
    sendJson(s, status, &b); jbFree(&b);
}

static int needAuth(sock_t s, const Request *rq, Role need, Who *w) {
    if (!authCheckSession(rq->token, &w->role, w->userID, w->name)) { sendErr(s, ERR_UNAUTHORIZED); return 0; }
    if (need != ROLE_NONE && w->role != need) { sendErr(s, ERR_FORBIDDEN); return 0; }
    return 1;
}

/* ---------- static files ---------- */

static const char *mimeFor(const char *p) {
    const char *dot = strrchr(p, '.');
    if (!dot) return "application/octet-stream";
    if (!strcmp(dot, ".html")) return "text/html; charset=utf-8";
    if (!strcmp(dot, ".css"))  return "text/css; charset=utf-8";
    if (!strcmp(dot, ".js"))   return "application/javascript; charset=utf-8";
    if (!strcmp(dot, ".json")) return "application/json";
    if (!strcmp(dot, ".svg"))  return "image/svg+xml";
    if (!strcmp(dot, ".png"))  return "image/png";
    if (!strcmp(dot, ".ico"))  return "image/x-icon";
    if (!strcmp(dot, ".txt"))  return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

static void serveStatic(sock_t s, const Request *rq, const char *webDir) {
    char rel[256], full[600];
    long size;
    char *data;
    FILE *fp;
    if (strcmp(rq->method, "GET") != 0 && strcmp(rq->method, "HEAD") != 0) { sendResp(s, 405, "text/plain", "Method not allowed", 18); return; }
    if (strcmp(rq->path, "/favicon.ico") == 0) { sendResp(s, 204, "text/plain", "", 0); return; }
    snprintf(rel, sizeof rel, "%s", strcmp(rq->path, "/") == 0 ? "/index.html" : rq->path);
    if (strstr(rel, "..") || strchr(rel, '\\')) { sendResp(s, 404, "text/plain", "Not found", 9); return; }
    snprintf(full, sizeof full, "%s%s", webDir, rel);
    fp = fopen(full, "rb");
    if (!fp) { sendResp(s, 404, "text/plain", "Not found", 9); return; }
    fseek(fp, 0, SEEK_END);
    size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (size < 0 || size > 20L * 1024 * 1024) { fclose(fp); sendResp(s, 404, "text/plain", "Not found", 9); return; }
    data = malloc((size_t)size + 1);
    if (!data) { fclose(fp); sendErr(s, ERR_MEMORY); return; }
    size = (long)fread(data, 1, (size_t)size, fp);
    fclose(fp);
    sendResp(s, 200, mimeFor(rel), data, (size_t)size);
    free(data);
}

/* ---------- API handlers ---------- */

static int parseDueField(const char *json, const char *key) {
    char t[32], clean[32];
    int n = 0;
    if (!jsonGetString(json, key, t, sizeof t)) return 0;
    for (int i = 0; t[i] && n < 31; i++) if (isdigit((unsigned char)t[i])) clean[n++] = t[i];
    clean[n] = '\0';
    return n == 8 ? atoi(clean) : -1;     /* -1 = present but malformed */
}

static void ticketReply(sock_t s, const Complaint *c, int rank, const char *complexity, const char *extra) {
    JsonBuf b; jbInit(&b);
    jbAppend(&b, "{\"ok\":true,\"ticket\":");
    jbTicket(&b, c, rank);
    jbPrintf(&b, ",\"queueSize\":%d,%s\"complexity\":", serviceQueueSize(), extra ? extra : "");
    jbString(&b, complexity);
    jbAppend(&b, "}");
    sendJson(s, 200, &b); jbFree(&b);
}

static void hLogin(sock_t s, const Request *rq) {
    char uid[MAX_ID_LEN], pw[64], tok[48], name[MAX_NAME_LEN], who[MAX_ID_LEN];
    Role role;
    if (!jsonGetString(rq->body, "userID", uid, sizeof uid) || !jsonGetString(rq->body, "password", pw, sizeof pw)) { sendErr(s, ERR_BAD_REQUEST); return; }
    if (!authLogin(uid, pw, tok, sizeof tok)) { sendMsg(s, 401, "ERR_UNAUTHORIZED", "Wrong user ID or password."); return; }
    authCheckSession(tok, &role, who, name);
    JsonBuf b; jbInit(&b);
    jbAppend(&b, "{\"ok\":true,\"token\":"); jbString(&b, tok);
    jbAppend(&b, ",\"userID\":"); jbString(&b, who);
    jbAppend(&b, ",\"name\":"); jbString(&b, name);
    jbAppend(&b, ",\"role\":"); jbString(&b, roleName(role));
    jbAppend(&b, "}");
    sendJson(s, 200, &b); jbFree(&b);
}

static void hSubmit(sock_t s, const Request *rq, const Who *w) {
    SubmitInput in;
    char type[32], name[MAX_NAME_LEN];
    Complaint *c = NULL;
    memset(&in, 0, sizeof in);
    snprintf(in.employeeID, sizeof in.employeeID, "%s", w->userID);
    if (jsonGetString(rq->body, "employeeName", name, sizeof name) && name[0]) snprintf(in.employeeName, sizeof in.employeeName, "%s", name);
    else snprintf(in.employeeName, sizeof in.employeeName, "%s", w->name);
    if (!jsonGetInt(rq->body, "positionTier", &in.positionTier) || !jsonGetInt(rq->body, "importance", &in.importance)
        || !jsonGetString(rq->body, "requestType", type, sizeof type)) { sendErr(s, ERR_BAD_REQUEST); return; }
    RequestType rt;
    if (!requestTypeFromString(type, &rt)) { sendErr(s, ERR_INVALID_TYPE); return; }
    in.requestType = (int)rt;
    in.dueDate = parseDueField(rq->body, "dueDate");
    if (in.dueDate <= 0) { sendErr(s, ERR_INVALID_DATE); return; }
    jsonGetString(rq->body, "description", in.description, sizeof in.description);
    ErrorCode e = submitTicket(&in, &c);
    if (e != ERR_NONE) { sendErr(s, e); return; }
    persistenceAutosave();
    ticketReply(s, c, computeRank(c), "Insert O(log n) + hash insert O(1); rank display O(n)", NULL);
}

static void hTicket(sock_t s, const Request *rq, const Who *w, const char *id) {
    TrackInfo ti;
    char extra[64];
    ErrorCode e;
    if (strcmp(rq->method, "GET") == 0) {
        e = trackTicket(id, &ti);
        if (e != ERR_NONE) { sendErr(s, e); return; }
        if (w->role == ROLE_EMPLOYEE && strcmp(ti.ticket->employeeID, w->userID) != 0) { sendErr(s, ERR_FORBIDDEN); return; }
        ticketReply(s, ti.ticket, ti.rank, "Hash lookup O(1) average; rank display O(n)", NULL);
    } else if (strcmp(rq->method, "PUT") == 0) {
        int imp = -1, due = 0, oldR = 0, newR = 0;
        if (w->role != ROLE_HR) { sendErr(s, ERR_FORBIDDEN); return; }
        if (!jsonGetInt(rq->body, "importance", &imp)) imp = -1;
        if (strstr(rq->body, "\"dueDate\"")) { due = parseDueField(rq->body, "dueDate"); if (due <= 0) { sendErr(s, ERR_INVALID_DATE); return; } }
        if (imp == -1 && due == 0) { sendErr(s, ERR_BAD_REQUEST); return; }
        e = escalateTicket(id, imp, due, &oldR, &newR);
        if (e != ERR_NONE) { sendErr(s, e); return; }
        persistenceAutosave();
        snprintf(extra, sizeof extra, "\"oldRank\":%d,\"newRank\":%d,", oldR, newR);
        ticketReply(s, serviceFindPending(id), newR, "Hash lookup O(1) + heapify up/down O(log n)", extra);
    } else if (strcmp(rq->method, "DELETE") == 0) {
        Complaint *out = NULL;
        e = withdrawTicket(id, w->role == ROLE_EMPLOYEE ? w->userID : NULL, &out);
        if (e != ERR_NONE) { sendErr(s, e); return; }
        persistenceAutosave();
        JsonBuf b; jbInit(&b);
        jbAppend(&b, "{\"ok\":true,\"withdrawn\":"); jbString(&b, id);
        jbPrintf(&b, ",\"queueSize\":%d,\"complexity\":\"Hash lookup O(1) + swap-with-last and re-heapify O(log n)\"}", serviceQueueSize());
        sendJson(s, 200, &b); jbFree(&b);
    } else sendResp(s, 405, "text/plain", "Method not allowed", 18);
}

static void hMyTickets(sock_t s, const Who *w) {
    Complaint **arr;
    int n = listByEmployee(w->userID, &arr);
    JsonBuf b; jbInit(&b);
    jbPrintf(&b, "{\"ok\":true,\"count\":%d,\"tickets\":[", n);
    for (int i = 0; i < n; i++) {
        if (i) jbAppend(&b, ",");
        jbTicket(&b, arr[i], arr[i]->status == ST_PENDING ? computeRank(arr[i]) : 0);
    }
    jbAppend(&b, "]}");
    sendJson(s, 200, &b); jbFree(&b); free(arr);
}

static void hPeek(sock_t s) {
    const Complaint *c = peekNext();
    JsonBuf b; jbInit(&b);
    jbAppend(&b, "{\"ok\":true,\"ticket\":");
    if (c) jbTicket(&b, c, 1); else jbAppend(&b, "null");
    jbPrintf(&b, ",\"queueSize\":%d,\"complexity\":\"O(1)\"}", serviceQueueSize());
    sendJson(s, 200, &b); jbFree(&b);
}

static void hDispatch(sock_t s, const Who *w) {
    Complaint *out = NULL;
    ErrorCode e = dispatchNext(w->userID, &out);
    if (e != ERR_NONE) { sendErr(s, e); return; }
    persistenceAutosave();
    if (out) ticketReply(s, out, 0, "extractMax O(log n)", NULL);
    else sendErr(s, ERR_MEMORY);
}

static int typeFilterFrom(const char *q) {
    char t[32]; RequestType rt;
    return (queryParam(q, "type", t, sizeof t) && requestTypeFromString(t, &rt)) ? (int)rt : -1;
}

static int tierFilterFrom(const char *q) {
    char t[16];
    return queryParam(q, "tier", t, sizeof t) ? atoi(t) : 0;
}

static void hQueue(sock_t s, const Request *rq, int topKMode) {
    Complaint **arr; int *rk;
    char kbuf[16];
    int k = 5, n;
    if (topKMode) {
        if (queryParam(rq->query, "k", kbuf, sizeof kbuf)) k = atoi(kbuf);
        if (k < 1) k = 1;
        if (k > 100) k = 100;
        n = topK(k, typeFilterFrom(rq->query), tierFilterFrom(rq->query), &arr, &rk);
    } else n = listQueueSorted(typeFilterFrom(rq->query), tierFilterFrom(rq->query), &arr, &rk);
    JsonBuf b; jbInit(&b);
    jbPrintf(&b, "{\"ok\":true,\"count\":%d,\"queueSize\":%d,\"tickets\":", n, serviceQueueSize());
    jbTicketList(&b, arr, n, rk);
    jbAppend(&b, ",\"complexity\":\"Sorted copy O(n log n); live heap not modified\"}");
    sendJson(s, 200, &b); jbFree(&b); free(arr); free(rk);
}

static void hBreaches(sock_t s) {
    Complaint **arr;
    int n = listBreaches(&arr), over, soon;
    serviceCountBreaches(&over, &soon);
    JsonBuf b; jbInit(&b);
    jbPrintf(&b, "{\"ok\":true,\"count\":%d,\"overdue\":%d,\"dueSoon\":%d,\"tickets\":[", n, over, soon);
    for (int i = 0; i < n; i++) { if (i) jbAppend(&b, ","); jbTicket(&b, arr[i], computeRank(arr[i])); }
    jbAppend(&b, "],\"complexity\":\"Linear scan O(n)\"}");
    sendJson(s, 200, &b); jbFree(&b); free(arr);
}

static void hAudit(sock_t s, const Request *rq) {
    char nb[16], **lines;
    int n = 100, c;
    if (queryParam(rq->query, "n", nb, sizeof nb)) n = atoi(nb);
    if (n < 1 || n > 1000) n = 100;
    c = readAuditLines(n, &lines);
    JsonBuf b; jbInit(&b);
    jbPrintf(&b, "{\"ok\":true,\"count\":%d,\"lines\":[", c);
    for (int i = 0; i < c; i++) { if (i) jbAppend(&b, ","); jbString(&b, lines[i]); }
    jbAppend(&b, "]}");
    sendJson(s, 200, &b); jbFree(&b); freeLines(lines, c);
}

static void hScenario(sock_t s, const char *numStr) {
    static char summary[8192];
    int n = atoi(numStr);
    int rc = runScenario(n, summary, sizeof summary);
    if (rc != 0) { sendErr(s, (ErrorCode)rc); return; }
    JsonBuf b; jbInit(&b);
    jbPrintf(&b, "{\"ok\":true,\"scenario\":%d,\"title\":", n); jbString(&b, scenarioTitle(n));
    jbAppend(&b, ",\"steps\":[");
    int first = 1;
    for (char *line = strtok(summary, "\n"); line; line = strtok(NULL, "\n")) {
        if (!first) jbAppend(&b, ",");
        jbString(&b, line); first = 0;
    }
    jbPrintf(&b, "],\"queueSize\":%d,\"capacity\":%d,\"demoMode\":%s}", serviceQueueSize(), serviceQueueCapacity(),
             persistenceAutosaveEnabled() ? "false" : "true");
    sendJson(s, 200, &b); jbFree(&b);
}

static void hStats(sock_t s) {
    int over, soon;
    serviceCountBreaches(&over, &soon);
    const Complaint *top = peekNext();
    JsonBuf b; jbInit(&b);
    jbPrintf(&b, "{\"ok\":true,\"pending\":%d,\"overdue\":%d,\"dueSoon\":%d,\"resolved\":%d,\"capacity\":%d,\"demoMode\":%s,\"top\":",
             serviceQueueSize(), over, soon, serviceResolvedCount(), serviceQueueCapacity(),
             persistenceAutosaveEnabled() ? "false" : "true");
    if (top) jbTicket(&b, top, 1); else jbAppend(&b, "null");
    jbAppend(&b, "}");
    sendJson(s, 200, &b); jbFree(&b);
}

static void handleApi(sock_t s, const Request *rq) {
    const char *p = rq->path;
    Who w;
    int isGet = strcmp(rq->method, "GET") == 0, isPost = strcmp(rq->method, "POST") == 0;

    if (strcmp(p, "/api/login") == 0 && isPost) { hLogin(s, rq); return; }
    if (strcmp(p, "/api/logout") == 0 && isPost) {
        authLogout(rq->token);
        sendResp(s, 200, "application/json", "{\"ok\":true}", 11);
        return;
    }
    if (strcmp(p, "/api/ticket") == 0 && isPost) { if (needAuth(s, rq, ROLE_EMPLOYEE, &w)) hSubmit(s, rq, &w); return; }
    if (strncmp(p, "/api/ticket/", 12) == 0) { if (needAuth(s, rq, ROLE_NONE, &w)) hTicket(s, rq, &w, p + 12); return; }
    if (strcmp(p, "/api/my-tickets") == 0 && isGet) { if (needAuth(s, rq, ROLE_EMPLOYEE, &w)) hMyTickets(s, &w); return; }

    /* everything below is HR only */
    if (!needAuth(s, rq, ROLE_HR, &w)) return;
    if (strcmp(p, "/api/peek") == 0 && isGet) { hPeek(s); return; }
    if (strcmp(p, "/api/dispatch") == 0 && isPost) { hDispatch(s, &w); return; }
    if (strcmp(p, "/api/queue") == 0 && isGet) { hQueue(s, rq, 0); return; }
    if (strcmp(p, "/api/topk") == 0 && isGet) { hQueue(s, rq, 1); return; }
    if (strcmp(p, "/api/breaches") == 0 && isGet) { hBreaches(s); return; }
    if (strcmp(p, "/api/audit") == 0 && isGet) { hAudit(s, rq); return; }
    if (strcmp(p, "/api/stats") == 0 && isGet) { hStats(s); return; }
    if (strncmp(p, "/api/scenario/", 14) == 0 && isPost) { hScenario(s, p + 14); return; }
    if (strcmp(p, "/api/refresh-scores") == 0 && isPost) {
        int n = serviceRefreshScores();
        persistenceAutosave();
        JsonBuf b; jbInit(&b);
        jbPrintf(&b, "{\"ok\":true,\"updated\":%d,\"queueSize\":%d,\"complexity\":\"Recompute O(n) + bottom-up heapify O(n)\"}", n, serviceQueueSize());
        sendJson(s, 200, &b); jbFree(&b);
        return;
    }
    if (strcmp(p, "/api/heap") == 0 && isGet) {
        JsonBuf b; jbInit(&b);
        jbAppend(&b, "{\"ok\":true,\"heap\":"); jbHeap(&b); jbAppend(&b, "}");
        sendJson(s, 200, &b); jbFree(&b);
        return;
    }
    sendMsg(s, 404, "ERR_NOT_FOUND", "Unknown API route.");
}

/* ---------- server loop ---------- */

int serverRun(int port, const char *webDir, int bindAll, volatile int *stopFlag) {
    static char buf[REQ_BUF];
    sock_t ls;
    struct sockaddr_in addr;
    int one = 1;
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls == SOCK_BAD) return 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    addr.sin_addr.s_addr = htonl(bindAll ? INADDR_ANY : INADDR_LOOPBACK);
    if (bind(ls, (struct sockaddr *)&addr, sizeof addr) != 0 || listen(ls, 16) != 0) {
        fprintf(stderr, "Could not listen on port %d (is another program using it?)\n", port);
        CLOSESOCK(ls);
        return 1;
    }
    while (!*stopFlag) {
        fd_set rf;
        struct timeval tv = { 0, 300000 };
        FD_ZERO(&rf); FD_SET(ls, &rf);
        if (select((int)ls + 1, &rf, NULL, NULL, &tv) <= 0) continue;
        sock_t c = accept(ls, NULL, NULL);
        if (c == SOCK_BAD) continue;
        Request rq;
        if (readRequest(c, buf, REQ_BUF, &rq)) {
            if (strcmp(rq.method, "OPTIONS") == 0) sendResp(c, 204, "text/plain", "", 0);
            else if (strncmp(rq.path, "/api/", 5) == 0) handleApi(c, &rq);
            else serveStatic(c, &rq, webDir);
        }
        CLOSESOCK(c);
    }
    CLOSESOCK(ls);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
