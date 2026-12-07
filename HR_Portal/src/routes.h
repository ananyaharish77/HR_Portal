/* routes.h - minimal hand-written HTTP/1.1 server + JSON API routing */
#ifndef ROUTES_H
#define ROUTES_H

/* Blocks until *stopFlag becomes non-zero. bindAll=0 listens on 127.0.0.1 only; 1 listens on all interfaces.
 * Returns 0 on clean exit, non-zero if the socket could not be opened. */
int serverRun(int port, const char *webDir, int bindAll, volatile int *stopFlag);

#endif
