/* scoring.h - priority score engine and tie-break comparator */
#ifndef SCORING_H
#define SCORING_H
#include "types.h"

time_t      scoringNow(void);                 /* current time (overridable for tests) */
void        scoringSetNow(time_t t);          /* 0 = use real clock */

int         daysUntilDue(int yyyymmdd, time_t now);      /* negative = overdue */
long        secondsUntilDue(int yyyymmdd, time_t now);   /* deadline = 23:59:59 of due date */
int         dateFromOffset(int days, time_t now);        /* today + days as YYYYMMDD */
int         dueDateUrgency(int daysLeft);
int         requestTypeWeight(RequestType t);
int         computeScore(const Complaint *c, time_t now);
int         compareTickets(const Complaint *a, const Complaint *b); /* >0 if a outranks b */

const char *requestTypeName(RequestType t);
int         requestTypeFromString(const char *s, RequestType *out); /* 1 on success */
const char *tierName(int tier);
const char *statusName(Status s);
int         statusFromString(const char *s, Status *out);
const char *priorityLabel(int score);         /* Critical / High / Medium / Low */

#endif
