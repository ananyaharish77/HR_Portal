/* persistence.c - tickets.csv parser/writer and resolved_audit.log */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "persistence.h"
#include "scoring.h"
#include "ticket_service.h"

static char g_dir[256] = DEFAULT_DATA_DIR;
static int  g_autosave = 1;
static int  g_audit = 1;

void persistenceSetDir(const char *dir) { strncpy(g_dir, dir, sizeof g_dir - 1); g_dir[sizeof g_dir - 1] = '\0'; }
const char *persistenceDir(void) { return g_dir; }
void persistencePath(const char *name, char *buf, size_t size) { snprintf(buf, size, "%s/%s", g_dir, name); }
void persistenceSetAutosave(int on) { g_autosave = on; }
int  persistenceAutosaveEnabled(void) { return g_autosave; }
void persistenceSetAuditEnabled(int on) { g_audit = on; }

/* splits in place on commas; the last field keeps any remaining text */
static int splitCsv(char *line, char *fields[], int max) {
    int n = 0;
    fields[n++] = line;
    for (char *p = line; *p; p++)
        if (*p == ',' && n < max) { *p = '\0'; fields[n++] = p + 1; }
    return n;
}

static void stripEol(char *s) {
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r')) s[--n] = '\0';
}

/* "+5" / "-2" = days from today (handy for demo datasets); otherwise YYYYMMDD */
static int parseDue(const char *f, time_t now) {
    if (f[0] == '+' || f[0] == '-') return dateFromOffset(atoi(f), now);
    return atoi(f);
}

/* negative value = seconds ago */
static long parseStamp(const char *f, time_t now) {
    long v = atol(f);
    return v < 0 ? (long)now + v : v;
}

/* Loads tickets (and archived rows). Bad rows are skipped and counted. */
int loadTicketsCSV(const char *path, int *skipped) {
    FILE *fp = fopen(path, "r");
    char line[1024];
    int loaded = 0, bad = 0, lineNo = 0;
    time_t now = scoringNow();
    if (!fp) { if (skipped) *skipped = 0; return -1; }
    while (fgets(line, sizeof line, fp)) {
        char *f[11];
        Complaint c;
        lineNo++;
        stripEol(line);
        if (lineNo == 1 && strncmp(line, "ticketID", 8) == 0) continue;   /* header */
        if (line[0] == '\0' || line[0] == '#') continue;
        memset(&c, 0, sizeof c);
        if (splitCsv(line, f, 11) < 11) { bad++; fprintf(stderr, "[csv] line %d skipped: too few columns\n", lineNo); continue; }
        strncpy(c.ticketID, f[0], MAX_ID_LEN - 1);
        strncpy(c.employeeID, f[1], MAX_ID_LEN - 1);
        strncpy(c.employeeName, f[2], MAX_NAME_LEN - 1);
        c.positionTier = atoi(f[3]);
        if (!requestTypeFromString(f[4], &c.requestType)) { bad++; fprintf(stderr, "[csv] line %d skipped: bad request type\n", lineNo); continue; }
        c.importance = atoi(f[5]);
        c.dueDate = parseDue(f[6], now);
        c.timestamp = parseStamp(f[7], now);
        if (!statusFromString(f[8], &c.status)) { bad++; fprintf(stderr, "[csv] line %d skipped: bad status\n", lineNo); continue; }
        strncpy(c.description, f[10], MAX_DESC_LEN - 1);
        ErrorCode e = submitTicketRaw(&c);
        if (e != ERR_NONE) { bad++; fprintf(stderr, "[csv] line %d skipped: %s\n", lineNo, errorMessageForCsv(e)); continue; }
        loaded++;
    }
    fclose(fp);
    if (skipped) *skipped = bad;
    return loaded;
}

static void writeRow(FILE *fp, const Complaint *c) {
    char desc[MAX_DESC_LEN];
    size_t i;
    for (i = 0; c->description[i] && i < sizeof desc - 1; i++) {
        char ch = c->description[i];
        desc[i] = (ch == ',' || ch == '\n' || ch == '\r') ? ';' : ch;
    }
    desc[i] = '\0';
    fprintf(fp, "%s,%s,%s,%d,%s,%d,%d,%ld,%s,%d,%s\n", c->ticketID, c->employeeID, c->employeeName,
            c->positionTier, requestTypeName(c->requestType), c->importance, c->dueDate, c->timestamp,
            statusName(c->status), c->compositeScore, desc);
}

/* Write to path.tmp, then rename so a crash cannot corrupt the live file. */
int saveTicketsCSV(const char *path) {
    char tmp[600];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *fp = fopen(tmp, "w");
    if (!fp) return -1;
    fprintf(fp, "ticketID,employeeID,employeeName,positionTier,requestType,importance,dueDate,timestamp,status,score,description\n");
    for (int i = 0; i < serviceQueueSize(); i++) writeRow(fp, serviceHeap()->data[i]);
    for (int i = 0; i < serviceArchiveCount(); i++) writeRow(fp, serviceArchiveAt(i));
    if (fclose(fp) != 0) return -1;
#ifdef _WIN32
    remove(path);
#endif
    return rename(tmp, path) == 0 ? 0 : -1;
}

void persistenceAutosave(void) {
    char p[300];
    if (!g_autosave) return;
    persistencePath("tickets.csv", p, sizeof p);
    saveTicketsCSV(p);
}

/* [YYYY-MM-DD HH:MM:SS] RESOLVED ticket=T1001 by=HR01 score=172 queue_size_after=17 */
void appendAudit(const char *event, const Complaint *c, const char *actor, int queueSizeAfter) {
    char p[300], ts[32];
    time_t now = time(NULL);
    FILE *fp;
    if (!g_audit) return;
    persistencePath("resolved_audit.log", p, sizeof p);
    fp = fopen(p, "a");
    if (!fp) return;
    strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", localtime(&now));
    fprintf(fp, "[%s] %s ticket=%s by=%s score=%d queue_size_after=%d\n", ts, event, c->ticketID, actor,
            c->compositeScore, queueSizeAfter);
    fclose(fp);
}

int readAuditLines(int n, char ***lines) {
    char p[300], buf[512];
    char **all = NULL;
    int count = 0, cap = 0;
    FILE *fp;
    persistencePath("resolved_audit.log", p, sizeof p);
    *lines = NULL;
    fp = fopen(p, "r");
    if (!fp) return 0;
    while (fgets(buf, sizeof buf, fp)) {
        stripEol(buf);
        if (!buf[0]) continue;
        if (count == cap) {
            cap = cap ? cap * 2 : 32;
            char **t = realloc(all, (size_t)cap * sizeof(char *));
            if (!t) break;
            all = t;
        }
        all[count] = malloc(strlen(buf) + 1);
        if (!all[count]) break;
        strcpy(all[count++], buf);
    }
    fclose(fp);
    if (n > 0 && count > n) {
        for (int i = 0; i < count - n; i++) free(all[i]);
        memmove(all, all + (count - n), (size_t)n * sizeof(char *));
        count = n;
    }
    *lines = all;
    return count;
}

void freeLines(char **lines, int n) {
    for (int i = 0; i < n; i++) free(lines[i]);
    free(lines);
}
