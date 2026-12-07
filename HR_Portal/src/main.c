/* main.c - starts the HR Triage web server
 * Usage: hrtriage [--port N] [--data DIR] [--web DIR] [--lan]     (Ctrl+C to stop) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include "config.h"
#include "auth.h"
#include "persistence.h"
#include "routes.h"
#include "ticket_service.h"

static volatile int g_stop = 0;
static void onSignal(int sig) { (void)sig; g_stop = 1; }

int main(int argc, char **argv) {
    int port = SERVER_PORT, bindAll = 0;
    const char *webDir = DEFAULT_WEB_DIR;
    char path[300];

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--data") && i + 1 < argc) persistenceSetDir(argv[++i]);
        else if (!strcmp(argv[i], "--web") && i + 1 < argc) webDir = argv[++i];
        else if (!strcmp(argv[i], "--lan")) bindAll = 1;
        else { printf("Usage: %s [--port N] [--data DIR] [--web DIR] [--lan]\n", argv[0]); return 1; }
    }

    if (serviceInit() != ERR_NONE) { fprintf(stderr, "Out of memory at startup\n"); return 1; }
    persistencePath("users.csv", path, sizeof path);
    int users = authLoadUsers(path);
    if (users < 0) { fprintf(stderr, "Cannot open %s. Run the program from the HR_Portal folder or pass --data.\n", path); return 1; }
    persistencePath("tickets.csv", path, sizeof path);
    int skipped = 0, loaded = loadTicketsCSV(path, &skipped);
    printf("HR Triage Engine\n  users loaded:   %d\n  tickets loaded: %d (%d skipped)\n", users, loaded < 0 ? 0 : loaded, skipped);

    signal(SIGINT, onSignal);
    signal(SIGTERM, onSignal);
    printf("  open:           http://localhost:%d%s\n  press Ctrl+C to stop and save\n", port, bindAll ? "  (also reachable on your LAN)" : "");
    int rc = serverRun(port, webDir, bindAll, &g_stop);

    if (persistenceAutosaveEnabled()) {
        persistencePath("tickets.csv", path, sizeof path);
        printf("\nSaving %s ... %s\n", path, saveTicketsCSV(path) == 0 ? "done" : "FAILED");
    } else printf("\nDemo scenario active: tickets.csv left untouched.\n");
    serviceShutdown();
    return rc;
}
