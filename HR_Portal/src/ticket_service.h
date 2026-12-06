/* ticket_service.h - business rules; routes and the console call ONLY this layer */
#ifndef TICKET_SERVICE_H
#define TICKET_SERVICE_H
#include "types.h"
#include "heap.h"

typedef struct {
    char        employeeID[MAX_ID_LEN];
    char        employeeName[MAX_NAME_LEN];
    int         positionTier;
    int         requestType;     /* RequestType value */
    int         importance;
    int         dueDate;
    char        description[MAX_DESC_LEN];
} SubmitInput;

typedef struct {
    const Complaint *ticket;
    int  rank;           /* 1-based among pending tickets; 0 if not pending */
    long secondsLeft;    /* until SLA deadline */
    int  queueSize;
} TrackInfo;

ErrorCode serviceInit(void);
void      serviceShutdown(void);
void      serviceReset(void);                          /* empty everything */

ErrorCode submitTicket(const SubmitInput *in, Complaint **out);      /* new ticket, new ID */
ErrorCode submitTicketRaw(const Complaint *src);                     /* keeps ID/timestamp (CSV, scenarios) */
ErrorCode trackTicket(const char *id, TrackInfo *out);
ErrorCode escalateTicket(const char *id, int newImportance, int newDueDate, int *oldRank, int *newRank);
ErrorCode withdrawTicket(const char *id, const char *employeeID, Complaint **out);
ErrorCode dispatchNext(const char *hrID, Complaint **out);
const Complaint *peekNext(void);

int  computeRank(const Complaint *c);                  /* O(n) */
int  listQueueSorted(int typeFilter, int tierFilter, Complaint ***out, int **ranks);
int  listBreaches(Complaint ***out);
int  topK(int k, int typeFilter, int tierFilter, Complaint ***out, int **ranks);
int  listByEmployee(const char *employeeID, Complaint ***out);
int  serviceRefreshScores(void);
void serviceCountBreaches(int *overdue, int *dueSoon);

const Complaint *serviceFindPending(const char *id);
int  serviceQueueSize(void);
int  serviceQueueCapacity(void);
int  serviceArchiveCount(void);
int  serviceResolvedCount(void);
const Complaint *serviceArchiveAt(int i);
const MaxHeap   *serviceHeap(void);
const HashTable *serviceHash(void);
const char *errorMessageForCsv(ErrorCode e);

#endif
