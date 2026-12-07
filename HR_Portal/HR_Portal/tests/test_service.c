/* test_service.c - business rules, edge cases, and the sync invariant under a 10,000 op stress test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ticket_service.h"
#include "persistence.h"
#include "scoring.h"
#include "validators.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static SubmitInput base(void) {
    SubmitInput in;
    memset(&in, 0, sizeof in);
    strcpy(in.employeeID, "E101"); strcpy(in.employeeName, "Asha Rao");
    in.positionTier = 3; in.requestType = REQ_PAYROLL; in.importance = 3;
    in.dueDate = dateFromOffset(10, scoringNow());
    strcpy(in.description, "test");
    return in;
}

int main(void) {
    persistenceSetAuditEnabled(0);
    persistenceSetAutosave(0);
    serviceInit();

    /* empty queue */
    Complaint *out = NULL;
    CHECK(dispatchNext("HR01", &out) == ERR_QUEUE_EMPTY);
    CHECK(peekNext() == NULL);

    /* validation */
    SubmitInput in = base();
    in.dueDate = 20261340;            CHECK(submitTicket(&in, &out) == ERR_INVALID_DATE);
    in = base(); in.dueDate = 20250101; CHECK(submitTicket(&in, &out) == ERR_INVALID_DATE);   /* past */
    in = base(); in.importance = 9;   CHECK(submitTicket(&in, &out) == ERR_INVALID_SEVERITY);
    in = base(); in.positionTier = 0; CHECK(submitTicket(&in, &out) == ERR_INVALID_TIER);
    in = base(); in.requestType = 77; CHECK(submitTicket(&in, &out) == ERR_INVALID_TYPE);
    in = base(); strcpy(in.employeeName, "R2D2!"); CHECK(submitTicket(&in, &out) == ERR_INVALID_NAME);
    in = base(); in.employeeName[0] = 0; CHECK(submitTicket(&in, &out) == ERR_EMPTY);
    CHECK(validDate(20240229) && !validDate(20230229) && !validDate(20261131));
    CHECK(serviceQueueSize() == 0);

    /* submit, track, tie-break, escalate */
    in = base(); CHECK(submitTicket(&in, &out) == ERR_NONE);
    char first[MAX_ID_LEN]; strcpy(first, out->ticketID);
    in.requestType = REQ_COMPLIANCE; in.importance = 5;
    CHECK(submitTicket(&in, &out) == ERR_NONE);
    char second[MAX_ID_LEN]; strcpy(second, out->ticketID);
    CHECK(strcmp(peekNext()->ticketID, second) == 0);
    TrackInfo ti;
    CHECK(trackTicket(first, &ti) == ERR_NONE && ti.rank == 2 && ti.secondsLeft > 0);
    CHECK(trackTicket("T9999", &ti) == ERR_NOT_FOUND);
    CHECK(trackTicket("bogus", &ti) == ERR_INVALID_ID);
    int oldR, newR;
    CHECK(escalateTicket(first, 5, dateFromOffset(0, scoringNow()), &oldR, &newR) == ERR_NONE);
    CHECK(oldR == 2 && newR <= oldR);
    CHECK(escalateTicket("T9999", 3, 0, &oldR, &newR) == ERR_NOT_FOUND);
    CHECK(escalateTicket(first, 8, 0, &oldR, &newR) == ERR_INVALID_SEVERITY);
    CHECK(heapIsValid(serviceHeap()));

    /* withdraw ownership + dispatch */
    CHECK(withdrawTicket(first, "E999", &out) == ERR_FORBIDDEN);
    CHECK(withdrawTicket(first, "E101", &out) == ERR_NONE && out->status == ST_WITHDRAWN);
    CHECK(withdrawTicket(first, "E101", &out) == ERR_NOT_PENDING);
    CHECK(dispatchNext("HR01", &out) == ERR_NONE && out->status == ST_RESOLVED);
    CHECK(serviceQueueSize() == 0 && serviceResolvedCount() == 1);
    CHECK(trackTicket(second, &ti) == ERR_NONE && ti.rank == 0);       /* archived */

    /* duplicate raw ID */
    Complaint raw; memset(&raw, 0, sizeof raw);
    strcpy(raw.ticketID, "T5000"); strcpy(raw.employeeID, "E1"); strcpy(raw.employeeName, "Test User");
    raw.positionTier = 2; raw.requestType = REQ_BENEFITS; raw.importance = 2;
    raw.dueDate = dateFromOffset(5, scoringNow()); raw.timestamp = 1;
    CHECK(submitTicketRaw(&raw) == ERR_NONE);
    CHECK(submitTicketRaw(&raw) == ERR_DUPLICATE);

    /* stress: 10,000 random operations, invariant checked throughout */
    serviceReset();
    srand(7);
    for (int op = 0; op < 10000; op++) {
        int r = rand() % 10;
        in = base();
        in.requestType = rand() % REQ_COUNT; in.importance = 1 + rand() % 5; in.positionTier = 1 + rand() % 5;
        in.dueDate = dateFromOffset(rand() % 45, scoringNow());
        if (r < 5 || serviceQueueSize() == 0) { submitTicket(&in, NULL); }
        else {
            int idx = rand() % serviceQueueSize();
            char id[MAX_ID_LEN]; strcpy(id, serviceHeap()->data[idx]->ticketID);
            if (r < 7) escalateTicket(id, 1 + rand() % 5, dateFromOffset(rand() % 45, scoringNow()), NULL, NULL);
            else if (r < 8) withdrawTicket(id, NULL, NULL);
            else if (r < 9) dispatchNext("HR01", NULL);
            else serviceRefreshScores();
        }
        if (op % 97 == 0) CHECK(heapIsValid(serviceHeap()));
    }
    CHECK(heapIsValid(serviceHeap()));
    for (int i = 0; i < serviceQueueSize(); i++) {
        const Complaint *c = serviceHeap()->data[i];
        CHECK(hashSearch(serviceHash(), c->ticketID)->heapIndex == i);
    }
    printf("stress: queue=%d archive=%d capacity=%d\n", serviceQueueSize(), serviceArchiveCount(), serviceQueueCapacity());

    Complaint **arr; int *rk;
    int n = listQueueSorted(-1, 0, &arr, &rk);
    for (int i = 1; i < n; i++) CHECK(compareTickets(arr[i - 1], arr[i]) >= 0);
    free(arr); free(rk);
    CHECK(heapIsValid(serviceHeap()));       /* sorting a copy must not disturb the heap */

    serviceShutdown();
    printf(fails ? "service: %d failure(s)\n" : "service: all checks passed\n", fails);
    return fails ? 1 : 0;
}
