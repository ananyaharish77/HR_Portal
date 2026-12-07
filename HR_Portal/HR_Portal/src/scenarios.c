/* scenarios.c - scripted demos that operate on the live heap through the service layer */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "scenarios.h"
#include "ticket_service.h"
#include "persistence.h"
#include "scoring.h"
#include "validators.h"

typedef struct { char *buf; int size; int len; } Out;

static const char *TITLES[SCENARIO_COUNT + 1] = {
    "Reset to baseline", "Normal Monday", "POSH Emergency", "Withheld Salary Crisis", "Executive vs Intern",
    "Tie-Break Demo", "SLA Deadline Moved Closer", "Severity Downgraded", "Employee Withdraws Mid-Queue",
    "Month-End Overdue Flood", "Capacity Overflow", "Edge-Case Gauntlet", "Restart and Recover"
};

const char *scenarioTitle(int n) { return (n >= 0 && n <= SCENARIO_COUNT) ? TITLES[n] : "Unknown"; }

static void say(Out *o, const char *fmt, ...) {
    va_list ap;
    if (o->len >= o->size - 2) return;
    va_start(ap, fmt);
    o->len += vsnprintf(o->buf + o->len, (size_t)(o->size - o->len - 1), fmt, ap);
    va_end(ap);
    if (o->len < o->size - 1) { o->buf[o->len++] = '\n'; o->buf[o->len] = '\0'; }
}

static int loadSet(Out *o, const char *file) {
    char path[400];
    int skipped = 0;
    snprintf(path, sizeof path, "%s/scenarios/%s", persistenceDir(), file);
    int n = loadTicketsCSV(path, &skipped);
    if (n < 0) { say(o, "Could not open %s", path); return ERR_IO; }
    say(o, "Loaded %d tickets from %s (queue capacity %d)", n, file, serviceQueueCapacity());
    return 0;
}

static void logTop(Out *o, int k) {
    Complaint **arr; int *rk;
    int n = listQueueSorted(-1, 0, &arr, &rk);
    for (int i = 0; i < n && i < k; i++)
        say(o, "  #%d  %s  score %d  %s  %s  due in %d day(s)", rk[i], arr[i]->ticketID, arr[i]->compositeScore,
            requestTypeName(arr[i]->requestType), tierName(arr[i]->positionTier),
            daysUntilDue(arr[i]->dueDate, scoringNow()));
    free(arr); free(rk);
}

static int rankOf(const char *id) {
    TrackInfo ti;
    return trackTicket(id, &ti) == ERR_NONE ? ti.rank : -1;
}

static int scoreOf(const char *id) {
    TrackInfo ti;
    return trackTicket(id, &ti) == ERR_NONE ? ti.ticket->compositeScore : -1;
}

static SubmitInput newInput(const char *emp, const char *name, int tier, int type, int imp, int days, const char *desc) {
    SubmitInput in;
    memset(&in, 0, sizeof in);
    strncpy(in.employeeID, emp, MAX_ID_LEN - 1);
    strncpy(in.employeeName, name, MAX_NAME_LEN - 1);
    strncpy(in.description, desc, MAX_DESC_LEN - 1);
    in.positionTier = tier; in.requestType = type; in.importance = imp;
    in.dueDate = dateFromOffset(days, scoringNow());
    return in;
}

static void edgeStep(Out *o, const char *label, ErrorCode got, ErrorCode want) {
    say(o, "%s  %s -> %s", got == want ? "PASS" : "FAIL", label, errorMessage(got));
}

int runScenario(int n, char *outSummary, int size) {
    Out o = { outSummary, size, 0 };
    int rc = 0;
    outSummary[0] = '\0';
    if (n < 0 || n > SCENARIO_COUNT) return ERR_BAD_REQUEST;

    serviceReset();
    persistenceSetAutosave(n == 0);      /* demo data must never overwrite data/tickets.csv */
    say(&o, "Scenario %d: %s", n, TITLES[n]);

    if (n == 0) {
        char p[300]; int skipped = 0, c;
        persistencePath("tickets.csv", p, sizeof p);
        c = loadTicketsCSV(p, &skipped);
        if (c < 0) { say(&o, "No tickets.csv found; starting with an empty queue."); return 0; }
        say(&o, "Reloaded %d tickets from tickets.csv. Autosave is on again.", c);
        return 0;
    }

    switch (n) {
    case 1:
        if ((rc = loadSet(&o, "s01_normal_monday.csv"))) return rc;
        say(&o, "Top 3 of a typical mixed queue:");
        logTop(&o, 3);
        break;
    case 2: {
        Complaint *c = NULL;
        SubmitInput in;
        if ((rc = loadSet(&o, "s02_posh_emergency.csv"))) return rc;
        say(&o, "Current top ticket: %s (score %d)", peekNext()->ticketID, peekNext()->compositeScore);
        in = newInput("E205", "Meera Iyer", 2, REQ_COMPLIANCE, 5, 1, "POSH: harassment complaint against a senior manager");
        submitTicket(&in, &c);
        say(&o, "New POSH complaint %s submitted: score %d, due tomorrow", c->ticketID, c->compositeScore);
        say(&o, "It jumped straight to rank %d of %d (root of the heap).", rankOf(c->ticketID), serviceQueueSize());
        logTop(&o, 3);
        break; }
    case 3:
        if ((rc = loadSet(&o, "s03_salary_crisis.csv"))) return rc;
        say(&o, "Three payroll tickets with near deadlines cluster at the top:");
        logTop(&o, 5);
        break;
    case 4:
        if ((rc = loadSet(&o, "s04_executive_vs_intern.csv"))) return rc;
        say(&o, "T4001: Executive, IT access, importance 4, due in 5 days");
        say(&o, "  5*4 + 4*5 + 3*5 + 6*5 = %d (rank %d)", scoreOf("T4001"), rankOf("T4001"));
        say(&o, "T4002: Intern, compliance report, importance 5, due in 5 days");
        say(&o, "  5*5 + 4*10 + 3*1 + 6*5 = %d (rank %d)", scoreOf("T4002"), rankOf("T4002"));
        say(&o, "Request type and severity outweigh seniority, so the intern's compliance report ranks higher.");
        break;
    case 5:
        if ((rc = loadSet(&o, "s05_tie_break.csv"))) return rc;
        say(&o, "T5001: score %d, due in 20 days -> rank %d", scoreOf("T5001"), rankOf("T5001"));
        say(&o, "T5002: score %d, due in 10 days -> rank %d", scoreOf("T5002"), rankOf("T5002"));
        say(&o, "Identical scores; the earlier due date wins the tie-break (T5002 first).");
        break;
    case 6: {
        int before, after;
        if ((rc = loadSet(&o, "s06_deadline_moved.csv"))) return rc;
        before = rankOf("T6003");
        escalateTicket("T6003", -1, dateFromOffset(1, scoringNow()), NULL, &after);
        say(&o, "T6003 SLA deadline moved from 25 days to 1 day");
        say(&o, "Score recalculated, heapifyUp ran: rank %d -> %d", before, after);
        logTop(&o, 3);
        break; }
    case 7: {
        int before, after;
        if ((rc = loadSet(&o, "s07_severity_downgraded.csv"))) return rc;
        before = rankOf("T7001");
        escalateTicket("T7001", 1, 0, NULL, &after);
        say(&o, "T7001 importance lowered from 5 to 1");
        say(&o, "Score recalculated, heapifyDown ran: rank %d -> %d", before, after);
        logTop(&o, 3);
        break; }
    case 8: {
        const MaxHeap *h;
        int mid;
        char id[MAX_ID_LEN];
        Complaint *gone = NULL;
        if ((rc = loadSet(&o, "s08_employee_withdrawal.csv"))) return rc;
        h = serviceHeap();
        mid = h->size / 2;
        strcpy(id, h->data[mid]->ticketID);
        say(&o, "%s sits at heap index %d; the last slot is %d", id, mid, h->size - 1);
        withdrawTicket(id, NULL, &gone);
        say(&o, "Swapped with the last element, removed from the hash table, re-heapified (queue now %d)", serviceQueueSize());
        say(&o, "Heap order and hash index consistent: %s", heapIsValid(serviceHeap()) ? "yes" : "NO");
        break; }
    case 9: {
        int over, soon;
        if ((rc = loadSet(&o, "s09_overdue_flood.csv"))) return rc;
        serviceCountBreaches(&over, &soon);
        say(&o, "SLA status: %d overdue, %d due within 24 hours, %d pending", over, soon, serviceQueueSize());
        say(&o, "Open the SLA Breach view to see them. Overdue tickets carry maximum urgency:");
        logTop(&o, 4);
        break; }
    case 10: {
        int capBefore, capAfter;
        if ((rc = loadSet(&o, "s10_capacity_overflow.csv"))) return rc;
        capBefore = serviceQueueCapacity();
        for (int i = 0; i < 55; i++) {
            Complaint c;
            memset(&c, 0, sizeof c);
            snprintf(c.ticketID, MAX_ID_LEN, "T%d", 20001 + i);
            strcpy(c.employeeID, "E300"); strcpy(c.employeeName, "Bulk Tester");
            c.positionTier = 1 + i % 5; c.requestType = (RequestType)(i % REQ_COUNT); c.importance = 1 + i % 5;
            c.dueDate = dateFromOffset(i % 40, scoringNow());
            c.timestamp = (long)scoringNow() - i; c.status = ST_PENDING;
            snprintf(c.description, MAX_DESC_LEN, "Bulk ticket %d", i + 1);
            submitTicketRaw(&c);
        }
        capAfter = serviceQueueCapacity();
        say(&o, "Inserted 55 more tickets: %d pending", serviceQueueSize());
        say(&o, "Capacity: %d -> %d (array doubled by realloc)", capBefore, capAfter);
        say(&o, "Heap valid: %s", heapIsValid(serviceHeap()) ? "yes" : "NO");
        break; }
    case 11: {
        SubmitInput in;
        Complaint dup;
        TrackInfo ti;
        Complaint *out = NULL;
        say(&o, "Queue is empty at the start.");
        edgeStep(&o, "Dispatch from an empty queue", dispatchNext("HR01", &out), ERR_QUEUE_EMPTY);
        if ((rc = loadSet(&o, "s11_edge_cases.csv"))) return rc;
        dup = *serviceFindPending("T9001");
        edgeStep(&o, "Duplicate ticket ID T9001", submitTicketRaw(&dup), ERR_DUPLICATE);
        in = newInput("E300", "Test User", 3, REQ_PAYROLL, 3, 5, "bad date");
        in.dueDate = 20261340;
        edgeStep(&o, "Invalid date 20261340", submitTicket(&in, &out), ERR_INVALID_DATE);
        in = newInput("E300", "Test User", 3, REQ_PAYROLL, 9, 5, "bad severity");
        edgeStep(&o, "Importance 9", submitTicket(&in, &out), ERR_INVALID_SEVERITY);
        edgeStep(&o, "Look up T9999", trackTicket("T9999", &ti), ERR_NOT_FOUND);
        say(&o, "Queue size unchanged at %d, heap valid: %s", serviceQueueSize(), heapIsValid(serviceHeap()) ? "yes" : "NO");
        break; }
    case 12: {
        char snap[300], topBefore[MAX_ID_LEN], topAfter[MAX_ID_LEN];
        int sizeBefore;
        if ((rc = loadSet(&o, "s12_restart_recover.csv"))) return rc;
        persistencePath("tickets_snapshot.csv", snap, sizeof snap);
        sizeBefore = serviceQueueSize();
        strcpy(topBefore, peekNext()->ticketID);
        say(&o, "Saved %d tickets to tickets_snapshot.csv (write to .tmp, then rename). Top is %s.", sizeBefore,
            saveTicketsCSV(snap) == 0 ? topBefore : "?");
        serviceReset();
        say(&o, "Server state wiped: queue size %d", serviceQueueSize());
        { int skipped; int c = loadTicketsCSV(snap, &skipped);
          say(&o, "Reloaded %d tickets from the snapshot", c); }
        strcpy(topAfter, peekNext() ? peekNext()->ticketID : "none");
        say(&o, "Queue size %d -> %d, top ticket %s -> %s: %s", sizeBefore, serviceQueueSize(), topBefore, topAfter,
            (sizeBefore == serviceQueueSize() && strcmp(topBefore, topAfter) == 0 && heapIsValid(serviceHeap())) ? "recovered exactly" : "MISMATCH");
        break; }
    }
    say(&o, "Demo mode: autosave is off. Use Reset to baseline to return to your real tickets.");
    return 0;
}
