/* scoring.c - deterministic score rules */
#include <string.h>
#include <strings.h>
#include "scoring.h"

static time_t g_nowOverride = 0;

time_t scoringNow(void) { return g_nowOverride ? g_nowOverride : time(NULL); }
void scoringSetNow(time_t t) { g_nowOverride = t; }

/* days since 1970-01-01 for a civil date; O(1) */
static long dayNumber(int y, int m, int d) {
    y -= (m <= 2);
    long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

/* O(1) */
int daysUntilDue(int yyyymmdd, time_t now) {
    struct tm lt = *localtime(&now);
    long today = dayNumber(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
    long due = dayNumber(yyyymmdd / 10000, (yyyymmdd / 100) % 100, yyyymmdd % 100);
    return (int)(due - today);
}

/* O(1) */
long secondsUntilDue(int yyyymmdd, time_t now) {
    struct tm t;
    memset(&t, 0, sizeof t);
    t.tm_year = yyyymmdd / 10000 - 1900;
    t.tm_mon = (yyyymmdd / 100) % 100 - 1;
    t.tm_mday = yyyymmdd % 100;
    t.tm_hour = 23; t.tm_min = 59; t.tm_sec = 59;
    t.tm_isdst = -1;
    return (long)difftime(mktime(&t), now);
}

/* O(1) */
int dateFromOffset(int days, time_t now) {
    struct tm lt = *localtime(&now);
    lt.tm_mday += days;
    lt.tm_hour = 12; lt.tm_isdst = -1;
    time_t t = mktime(&lt);
    struct tm r = *localtime(&t);
    return (r.tm_year + 1900) * 10000 + (r.tm_mon + 1) * 100 + r.tm_mday;
}

int dueDateUrgency(int d) {
    if (d < 0)  return 10;   /* overdue */
    if (d <= 1) return 9;
    if (d <= 3) return 7;
    if (d <= 7) return 5;
    if (d <= 30) return 3;
    return 1;
}

int requestTypeWeight(RequestType t) {
    switch (t) {
        case REQ_COMPLIANCE: return 10;
        case REQ_PAYROLL:    return 8;
        case REQ_BENEFITS:   return 6;
        case REQ_IT:         return 5;
        default:             return 2;
    }
}

int computeScore(const Complaint *c, time_t now) {
    return W_IMPORTANCE * c->importance
         + W_REQTYPE * requestTypeWeight(c->requestType)
         + W_POSITION * c->positionTier
         + W_DUE * dueDateUrgency(daysUntilDue(c->dueDate, now));
}

/* Higher score first; tie -> earlier due date; tie -> earlier submission; tie -> smaller ID */
int compareTickets(const Complaint *a, const Complaint *b) {
    if (a->compositeScore != b->compositeScore) return a->compositeScore - b->compositeScore;
    if (a->dueDate != b->dueDate) return b->dueDate - a->dueDate;
    if (a->timestamp != b->timestamp) return a->timestamp < b->timestamp ? 1 : -1;
    return strcmp(b->ticketID, a->ticketID);
}

static const char *REQ_NAMES[REQ_COUNT] = { "COMPLIANCE", "PAYROLL", "BENEFITS", "IT_ACCESS", "LEAVE_POLICY" };
const char *requestTypeName(RequestType t) { return (t >= 0 && t < REQ_COUNT) ? REQ_NAMES[t] : "UNKNOWN"; }

int requestTypeFromString(const char *s, RequestType *out) {
    for (int i = 0; i < REQ_COUNT; i++)
        if (s && strcasecmp(s, REQ_NAMES[i]) == 0) { *out = (RequestType)i; return 1; }
    return 0;
}

const char *tierName(int tier) {
    static const char *n[] = { "Unknown", "Intern", "Associate", "Senior", "Manager", "Executive" };
    return (tier >= 1 && tier <= 5) ? n[tier] : n[0];
}

const char *statusName(Status s) {
    return s == ST_PENDING ? "PENDING" : s == ST_RESOLVED ? "RESOLVED" : "WITHDRAWN";
}

int statusFromString(const char *s, Status *out) {
    if (!s) return 0;
    if (!strcasecmp(s, "PENDING"))   { *out = ST_PENDING;   return 1; }
    if (!strcasecmp(s, "RESOLVED"))  { *out = ST_RESOLVED;  return 1; }
    if (!strcasecmp(s, "WITHDRAWN")) { *out = ST_WITHDRAWN; return 1; }
    return 0;
}

const char *priorityLabel(int score) {
    if (score >= 100) return "Critical";
    if (score >= 75)  return "High";
    if (score >= 50)  return "Medium";
    return "Low";
}
