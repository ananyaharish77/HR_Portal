/* json_out.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "json_out.h"
#include "scoring.h"
#include "validators.h"
#include "ticket_service.h"

void jbInit(JsonBuf *b) { b->cap = 1024; b->len = 0; b->buf = malloc(b->cap); if (b->buf) b->buf[0] = '\0'; }
void jbFree(JsonBuf *b) { free(b->buf); b->buf = NULL; b->len = b->cap = 0; }

static int jbReserve(JsonBuf *b, size_t extra) {
    if (!b->buf) return 0;
    if (b->len + extra + 1 > b->cap) {
        size_t nc = b->cap * 2;
        while (nc < b->len + extra + 1) nc *= 2;
        char *t = realloc(b->buf, nc);
        if (!t) return 0;
        b->buf = t; b->cap = nc;
    }
    return 1;
}

void jbAppend(JsonBuf *b, const char *s) {
    size_t n = strlen(s);
    if (!jbReserve(b, n)) return;
    memcpy(b->buf + b->len, s, n + 1);
    b->len += n;
}

void jbPrintf(JsonBuf *b, const char *fmt, ...) {
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n > 0 && jbReserve(b, (size_t)n)) {
        vsnprintf(b->buf + b->len, (size_t)n + 1, fmt, ap2);
        b->len += (size_t)n;
    }
    va_end(ap2);
}

void jbString(JsonBuf *b, const char *s) {
    jbAppend(b, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"') jbAppend(b, "\\\"");
        else if (c == '\\') jbAppend(b, "\\\\");
        else if (c == '\n') jbAppend(b, "\\n");
        else if (c == '\r') jbAppend(b, "\\r");
        else if (c == '\t') jbAppend(b, "\\t");
        else if (c < 0x20) jbPrintf(b, "\\u%04x", c);
        else { char t[2] = { (char)c, 0 }; jbAppend(b, t); }
    }
    jbAppend(b, "\"");
}

void jbTicket(JsonBuf *b, const Complaint *c, int rank) {
    time_t now = scoringNow();
    jbAppend(b, "{\"id\":");           jbString(b, c->ticketID);
    jbAppend(b, ",\"employeeID\":");   jbString(b, c->employeeID);
    jbAppend(b, ",\"employeeName\":"); jbString(b, c->employeeName);
    jbPrintf(b, ",\"tier\":%d,\"tierName\":", c->positionTier); jbString(b, tierName(c->positionTier));
    jbAppend(b, ",\"requestType\":");  jbString(b, requestTypeName(c->requestType));
    jbPrintf(b, ",\"importance\":%d,\"dueDate\":%d,\"timestamp\":%ld", c->importance, c->dueDate, c->timestamp);
    jbAppend(b, ",\"status\":");       jbString(b, statusName(c->status));
    jbPrintf(b, ",\"score\":%d,\"priority\":", c->compositeScore); jbString(b, priorityLabel(c->compositeScore));
    jbPrintf(b, ",\"rank\":%d,\"daysLeft\":%d,\"secondsLeft\":%ld,\"description\":", rank,
             daysUntilDue(c->dueDate, now), secondsUntilDue(c->dueDate, now));
    jbString(b, c->description);
    jbAppend(b, "}");
}

void jbTicketList(JsonBuf *b, Complaint **arr, int n, const int *ranks) {
    jbAppend(b, "[");
    for (int i = 0; i < n; i++) {
        if (i) jbAppend(b, ",");
        jbTicket(b, arr[i], ranks ? ranks[i] : 0);
    }
    jbAppend(b, "]");
}

void jbHeap(JsonBuf *b) {
    const MaxHeap *h = serviceHeap();
    const HashTable *t = serviceHash();
    jbPrintf(b, "{\"size\":%d,\"capacity\":%d,\"nodes\":[", h->size, h->capacity);
    for (int i = 0; i < h->size; i++) {
        const Complaint *c = h->data[i];
        if (i) jbAppend(b, ",");
        jbPrintf(b, "{\"index\":%d,\"parent\":%d,\"score\":%d,\"id\":", i, i ? (i - 1) / 2 : -1, c->compositeScore);
        jbString(b, c->ticketID);
        jbAppend(b, ",\"priority\":"); jbString(b, priorityLabel(c->compositeScore));
        jbAppend(b, "}");
    }
    jbPrintf(b, "],\"bucketCount\":%d,\"hashCount\":%d,\"longestChain\":%d,\"loadFactor\":%.2f,\"buckets\":[",
             t->bucketCount, t->count, hashLongestChain(t), hashLoadFactor(t));
    for (int i = 0; i < t->bucketCount; i++) {
        if (i) jbAppend(b, ",");
        jbAppend(b, "[");
        for (HashNode *n = t->buckets[i]; n; n = n->next) {
            jbAppend(b, "{\"id\":"); jbString(b, n->ticketID);
            jbPrintf(b, ",\"heapIndex\":%d}", n->heapIndex);
            if (n->next) jbAppend(b, ",");
        }
        jbAppend(b, "]");
    }
    jbAppend(b, "]}");
}

void jbError(JsonBuf *b, ErrorCode e) {
    jbAppend(b, "{\"ok\":false,\"code\":"); jbString(b, errorCodeName(e));
    jbAppend(b, ",\"message\":");           jbString(b, errorMessage(e));
    jbAppend(b, "}");
}

/* ---- minimal reader for flat objects: {"a":"x","b":5} ---- */

static const char *findKey(const char *json, const char *key) {
    char pat[80];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = json;
    while ((p = strstr(p, pat)) != NULL) {
        const char *q = p + strlen(pat);
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        if (*q == ':') {
            q++;
            while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
            return q;
        }
        p += strlen(pat);
    }
    return NULL;
}

int jsonGetString(const char *json, const char *key, char *out, size_t size) {
    const char *p = json ? findKey(json, key) : NULL;
    size_t n = 0;
    if (!p || size == 0) return 0;
    if (*p == '"') {
        for (p++; *p && *p != '"' && n < size - 1; p++) {
            if (*p == '\\' && p[1]) {
                p++;
                out[n++] = *p == 'n' ? '\n' : *p == 't' ? '\t' : *p;
            } else out[n++] = *p;
        }
    } else {
        while (*p && *p != ',' && *p != '}' && *p != ' ' && *p != '\n' && *p != '\r' && n < size - 1) out[n++] = *p++;
    }
    out[n] = '\0';
    return 1;
}

int jsonGetInt(const char *json, const char *key, int *out) {
    char tmp[32], *end;
    if (!jsonGetString(json, key, tmp, sizeof tmp) || !tmp[0]) return 0;
    long v = strtol(tmp, &end, 10);
    if (*end != '\0') return 0;
    *out = (int)v;
    return 1;
}
