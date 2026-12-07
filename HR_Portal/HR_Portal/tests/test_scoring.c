/* test_scoring.c - weights, urgency bands, tie-break order */
#include <stdio.h>
#include <string.h>
#include "scoring.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void) {
    time_t now = 1796385600;   /* fixed clock */
    scoringSetNow(now);

    CHECK(dueDateUrgency(-1) == 10);
    CHECK(dueDateUrgency(0) == 9);
    CHECK(dueDateUrgency(1) == 9);
    CHECK(dueDateUrgency(3) == 7);
    CHECK(dueDateUrgency(7) == 5);
    CHECK(dueDateUrgency(30) == 3);
    CHECK(dueDateUrgency(31) == 1);

    CHECK(requestTypeWeight(REQ_COMPLIANCE) == 10);
    CHECK(requestTypeWeight(REQ_PAYROLL) == 8);
    CHECK(requestTypeWeight(REQ_LEAVE) == 2);

    Complaint c;
    memset(&c, 0, sizeof c);
    c.importance = 5; c.requestType = REQ_COMPLIANCE; c.positionTier = 5;
    c.dueDate = dateFromOffset(-2, now);            /* overdue */
    CHECK(daysUntilDue(c.dueDate, now) == -2);
    CHECK(computeScore(&c, now) == 5 * 5 + 4 * 10 + 3 * 5 + 6 * 10);   /* max = 140 */

    c.dueDate = dateFromOffset(10, now);
    CHECK(daysUntilDue(c.dueDate, now) == 10);
    CHECK(computeScore(&c, now) == 25 + 40 + 15 + 18);

    /* tie-break: same score, earlier due date outranks */
    Complaint a, b;
    memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
    strcpy(a.ticketID, "T1"); strcpy(b.ticketID, "T2");
    a.compositeScore = b.compositeScore = 80;
    a.dueDate = 20261210; b.dueDate = 20261220;
    CHECK(compareTickets(&a, &b) > 0);
    CHECK(compareTickets(&b, &a) < 0);
    b.dueDate = a.dueDate;
    a.timestamp = 100; b.timestamp = 200;            /* earlier submission wins next */
    CHECK(compareTickets(&a, &b) > 0);
    b.timestamp = a.timestamp;
    CHECK(compareTickets(&a, &b) > 0);               /* final tie: smaller ID */
    a.compositeScore = 81;
    CHECK(compareTickets(&a, &b) > 0);

    CHECK(strcmp(priorityLabel(120), "Critical") == 0);
    CHECK(strcmp(priorityLabel(60), "Medium") == 0);
    CHECK(strcmp(priorityLabel(30), "Low") == 0);

    RequestType t;
    CHECK(requestTypeFromString("payroll", &t) && t == REQ_PAYROLL);
    CHECK(!requestTypeFromString("nonsense", &t));

    printf(fails ? "scoring: %d failure(s)\n" : "scoring: all checks passed\n", fails);
    return fails ? 1 : 0;
}
