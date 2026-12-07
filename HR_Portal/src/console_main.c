/* console_main.c - menu-driven CLI over the same service layer (fallback demo, no browser needed) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "persistence.h"
#include "scenarios.h"
#include "scoring.h"
#include "ticket_service.h"
#include "validators.h"

static void readLine(const char *prompt, char *out, size_t size) {
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(out, (int)size, stdin)) { out[0] = '\0'; return; }
    out[strcspn(out, "\r\n")] = '\0';
}

static int readInt(const char *prompt) {
    char b[64];
    readLine(prompt, b, sizeof b);
    return atoi(b);
}

static void printHeader(void) {
    printf("\n%-4s %-8s %-18s %-12s %-13s %-5s %-9s %-8s\n", "Rank", "Ticket", "Employee", "Tier", "Type", "Score", "Due", "Priority");
    printf("---------------------------------------------------------------------------------------\n");
}

static void printRow(const Complaint *c, int rank) {
    printf("%-4d %-8s %-18.18s %-12s %-13s %-5d %-9d %-8s\n", rank, c->ticketID, c->employeeName,
           tierName(c->positionTier), requestTypeName(c->requestType), c->compositeScore, c->dueDate,
           priorityLabel(c->compositeScore));
}

static void showQueue(int typeFilter, int tierFilter, int k) {
    Complaint **arr; int *rk;
    int n = k > 0 ? topK(k, typeFilter, tierFilter, &arr, &rk) : listQueueSorted(typeFilter, tierFilter, &arr, &rk);
    if (n == 0) printf("No matching pending tickets.\n");
    else { printHeader(); for (int i = 0; i < n; i++) printRow(arr[i], rk[i]); }
    free(arr); free(rk);
}

static void menu(void) {
    printf("\n=========== HR TRIAGE ENGINE (console) ===========\n"
           " 1 Submit complaint        7 Show queue (ranked)\n"
           " 2 Track ticket            8 SLA breach view\n"
           " 3 Peek next urgent        9 Top-K report\n"
           " 4 Dispatch next urgent   10 Run preset scenario (1-12, 0 = reset)\n"
           " 5 Escalate / modify      11 Save to tickets.csv\n"
           " 6 Withdraw ticket         0 Exit\n"
           "Queue: %d pending, capacity %d\n", serviceQueueSize(), serviceQueueCapacity());
}

int main(void) {
    char path[300], buf[MAX_DESC_LEN], id[MAX_ID_LEN];
    int skipped = 0;
    serviceInit();
    persistencePath("tickets.csv", path, sizeof path);
    int n = loadTicketsCSV(path, &skipped);
    printf("Loaded %d tickets (%d skipped).\n", n < 0 ? 0 : n, skipped);

    for (;;) {
        menu();
        int choice = readInt("Choose: ");
        ErrorCode e;
        if (choice == 0) break;
        switch (choice) {
        case 1: {
            SubmitInput in; Complaint *c = NULL; RequestType rt;
            memset(&in, 0, sizeof in);
            readLine("Employee ID: ", in.employeeID, sizeof in.employeeID);
            readLine("Employee name: ", in.employeeName, sizeof in.employeeName);
            in.positionTier = readInt("Position tier (1 Intern .. 5 Executive): ");
            readLine("Type (COMPLIANCE/PAYROLL/BENEFITS/IT_ACCESS/LEAVE_POLICY): ", buf, sizeof buf);
            if (!requestTypeFromString(buf, &rt)) { printf("Error: %s\n", errorMessage(ERR_INVALID_TYPE)); break; }
            in.requestType = (int)rt;
            in.importance = readInt("Importance (1-5): ");
            in.dueDate = readInt("Due date (YYYYMMDD): ");
            readLine("Description: ", in.description, sizeof in.description);
            e = submitTicket(&in, &c);
            if (e) printf("Error: %s\n", errorMessage(e));
            else { printf("Created %s, score %d, rank %d\n", c->ticketID, c->compositeScore, computeRank(c)); persistenceAutosave(); }
            break; }
        case 2: {
            TrackInfo ti;
            readLine("Ticket ID: ", id, sizeof id);
            e = trackTicket(id, &ti);
            if (e) { printf("Error: %s\n", errorMessage(e)); break; }
            printHeader(); printRow(ti.ticket, ti.rank);
            printf("Status %s | SLA left: %ld hours\n", statusName(ti.ticket->status), ti.secondsLeft / 3600);
            break; }
        case 3: {
            const Complaint *c = peekNext();
            if (!c) printf("Error: %s\n", errorMessage(ERR_QUEUE_EMPTY));
            else { printHeader(); printRow(c, 1); }
            break; }
        case 4: {
            Complaint *c = NULL;
            e = dispatchNext("CONSOLE", &c);
            if (e) printf("Error: %s\n", errorMessage(e));
            else { printf("Resolved %s (score %d). %d left.\n", c->ticketID, c->compositeScore, serviceQueueSize()); persistenceAutosave(); }
            break; }
        case 5: {
            int imp, due, o, nw;
            readLine("Ticket ID: ", id, sizeof id);
            imp = readInt("New importance (1-5, 0 = keep): ");
            due = readInt("New due date YYYYMMDD (0 = keep): ");
            e = escalateTicket(id, imp == 0 ? -1 : imp, due, &o, &nw);
            if (e) printf("Error: %s\n", errorMessage(e));
            else { printf("Rank %d -> %d\n", o, nw); persistenceAutosave(); }
            break; }
        case 6:
            readLine("Ticket ID: ", id, sizeof id);
            e = withdrawTicket(id, NULL, NULL);
            if (e) printf("Error: %s\n", errorMessage(e)); else { printf("Withdrawn.\n"); persistenceAutosave(); }
            break;
        case 7: showQueue(-1, 0, 0); break;
        case 8: {
            Complaint **arr; int c = listBreaches(&arr);
            if (!c) printf("No overdue or due-soon tickets.\n");
            else { printHeader(); for (int i = 0; i < c; i++) printRow(arr[i], computeRank(arr[i])); }
            free(arr);
            break; }
        case 9: {
            RequestType rt; int tf = -1;
            int k = readInt("K: ");
            readLine("Type filter (blank = all): ", buf, sizeof buf);
            if (buf[0] && requestTypeFromString(buf, &rt)) tf = (int)rt;
            showQueue(tf, 0, k > 0 ? k : 5);
            break; }
        case 10: {
            static char out[8192];
            int s = readInt("Scenario number (0-12): ");
            int rc = runScenario(s, out, sizeof out);
            if (rc) printf("Error: %s\n", errorMessage((ErrorCode)rc)); else printf("\n%s", out);
            break; }
        case 11:
            persistencePath("tickets.csv", path, sizeof path);
            printf(saveTicketsCSV(path) == 0 ? "Saved.\n" : "Save failed.\n");
            break;
        default: printf("Unknown choice.\n");
        }
    }
    persistencePath("tickets.csv", path, sizeof path);
    if (persistenceAutosaveEnabled()) saveTicketsCSV(path);
    serviceShutdown();
    return 0;
}
