/* ticket_service.c - owns the global heap, hash index and the resolved archive */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ticket_service.h"
#include "scoring.h"
#include "validators.h"
#include "persistence.h"

static MaxHeap    *g_heap = NULL;
static HashTable  *g_hash = NULL;
static Complaint **g_arch = NULL;      /* resolved + withdrawn tickets */
static int g_archCount = 0, g_archCap = 0;
static int g_nextId = 1001;

ErrorCode serviceInit(void) {
    g_hash = hashCreate(HASH_BUCKETS);
    g_heap = g_hash ? heapCreate(INITIAL_HEAP_CAPACITY, g_hash) : NULL;
    g_arch = NULL; g_archCount = 0; g_archCap = 0; g_nextId = 1001;
    return (g_hash && g_heap) ? ERR_NONE : ERR_MEMORY;
}

void serviceShutdown(void) {
    heapFree(g_heap, 1);
    hashFree(g_hash);
    for (int i = 0; i < g_archCount; i++) free(g_arch[i]);
    free(g_arch);
    g_heap = NULL; g_hash = NULL; g_arch = NULL; g_archCount = g_archCap = 0;
}

void serviceReset(void) { serviceShutdown(); serviceInit(); }

static ErrorCode archPush(Complaint *c) {
    if (g_archCount == g_archCap) {
        int nc = g_archCap ? g_archCap * 2 : 16;
        Complaint **t = realloc(g_arch, (size_t)nc * sizeof(Complaint *));
        if (!t) return ERR_MEMORY;
        g_arch = t; g_archCap = nc;
    }
    g_arch[g_archCount++] = c;
    return ERR_NONE;
}

static Complaint *pendingByID(const char *id) {
    HashNode *n = hashSearch(g_hash, id);      /* O(1) average */
    return n ? g_heap->data[n->heapIndex] : NULL;
}

static Complaint *archiveByID(const char *id) {
    for (int i = 0; i < g_archCount; i++) if (strcmp(g_arch[i]->ticketID, id) == 0) return g_arch[i];
    return NULL;
}

const Complaint *serviceFindPending(const char *id) { return pendingByID(id); }

int computeRank(const Complaint *c) {
    int rank = 1;
    for (int i = 0; i < g_heap->size; i++) if (compareTickets(g_heap->data[i], c) > 0) rank++;
    return rank;
}

static void bumpNextId(const char *id) {
    int n;
    if (sscanf(id + 1, "%d", &n) == 1 && n >= g_nextId) g_nextId = n + 1;
}

/* takes ownership of c (heap allocated) */
static ErrorCode addComplaint(Complaint *c) {
    ErrorCode e;
    if (c->status == ST_PENDING) {
        c->compositeScore = computeScore(c, scoringNow());
        e = heapInsert(g_heap, c);
    } else {
        e = archPush(c);
    }
    if (e != ERR_NONE) free(c);
    return e;
}

ErrorCode submitTicketRaw(const Complaint *src) {
    if (!validTicketID(src->ticketID)) return ERR_INVALID_ID;
    if (!validName(src->employeeName)) return ERR_INVALID_NAME;
    if (!src->employeeID[0]) return ERR_EMPTY;
    if (!validTier(src->positionTier)) return ERR_INVALID_TIER;
    if (!validImportance(src->importance)) return ERR_INVALID_SEVERITY;
    if (src->requestType < 0 || src->requestType >= REQ_COUNT) return ERR_INVALID_TYPE;
    if (!validDate(src->dueDate)) return ERR_INVALID_DATE;
    if (pendingByID(src->ticketID) || archiveByID(src->ticketID)) return ERR_DUPLICATE;
    Complaint *c = malloc(sizeof *c);
    if (!c) return ERR_MEMORY;
    *c = *src;
    c->ticketID[MAX_ID_LEN - 1] = '\0';
    bumpNextId(c->ticketID);
    return addComplaint(c);
}

ErrorCode submitTicket(const SubmitInput *in, Complaint **out) {
    if (!in->employeeID[0] || !in->employeeName[0]) return ERR_EMPTY;
    if (!validName(in->employeeName)) return ERR_INVALID_NAME;
    if (!validTier(in->positionTier)) return ERR_INVALID_TIER;
    if (in->requestType < 0 || in->requestType >= REQ_COUNT) return ERR_INVALID_TYPE;
    if (!validImportance(in->importance)) return ERR_INVALID_SEVERITY;
    if (!validDate(in->dueDate) || daysUntilDue(in->dueDate, scoringNow()) < 0) return ERR_INVALID_DATE;
    Complaint *c = calloc(1, sizeof *c);
    if (!c) return ERR_MEMORY;
    do { snprintf(c->ticketID, MAX_ID_LEN, "T%d", g_nextId++); }
    while (pendingByID(c->ticketID) || archiveByID(c->ticketID));
    snprintf(c->employeeID, MAX_ID_LEN, "%s", in->employeeID);
    snprintf(c->employeeName, MAX_NAME_LEN, "%s", in->employeeName);
    snprintf(c->description, MAX_DESC_LEN, "%s", in->description);
    c->positionTier = in->positionTier;
    c->requestType = (RequestType)in->requestType;
    c->importance = in->importance;
    c->dueDate = in->dueDate;
    c->timestamp = (long)scoringNow();
    c->status = ST_PENDING;
    if (out) *out = c;                 /* valid until the ticket leaves the queue */
    ErrorCode e = addComplaint(c);
    if (e != ERR_NONE && out) *out = NULL;
    return e;
}

ErrorCode trackTicket(const char *id, TrackInfo *out) {
    const Complaint *c = pendingByID(id);
    if (!validTicketID(id)) return ERR_INVALID_ID;
    out->queueSize = g_heap->size;
    out->rank = 0;
    if (c) out->rank = computeRank(c);
    else if (!(c = archiveByID(id))) return ERR_NOT_FOUND;
    out->ticket = c;
    out->secondsLeft = secondsUntilDue(c->dueDate, scoringNow());
    return ERR_NONE;
}

/* importance -1 / dueDate 0 mean "leave unchanged" */
ErrorCode escalateTicket(const char *id, int newImp, int newDue, int *oldRank, int *newRank) {
    HashNode *n = hashSearch(g_hash, id);
    if (!n) return archiveByID(id) ? ERR_NOT_PENDING : ERR_NOT_FOUND;
    if (newImp != -1 && !validImportance(newImp)) return ERR_INVALID_SEVERITY;
    if (newDue != 0 && !validDate(newDue)) return ERR_INVALID_DATE;
    Complaint *c = g_heap->data[n->heapIndex];
    if (oldRank) *oldRank = computeRank(c);
    if (newImp != -1) c->importance = newImp;
    if (newDue != 0) c->dueDate = newDue;
    c->compositeScore = computeScore(c, scoringNow());
    heapUpdateKey(g_heap, n->heapIndex);
    if (newRank) *newRank = computeRank(c);
    return ERR_NONE;
}

ErrorCode withdrawTicket(const char *id, const char *employeeID, Complaint **out) {
    HashNode *n = hashSearch(g_hash, id);
    if (!n) return archiveByID(id) ? ERR_NOT_PENDING : ERR_NOT_FOUND;
    Complaint *c = g_heap->data[n->heapIndex];
    if (employeeID && strcmp(c->employeeID, employeeID) != 0) return ERR_FORBIDDEN;
    ErrorCode e = heapRemoveAt(g_heap, n->heapIndex, &c);
    if (e != ERR_NONE) return e;
    c->status = ST_WITHDRAWN;
    appendAudit("WITHDRAWN", c, employeeID ? employeeID : "HR", g_heap->size);
    if (archPush(c) != ERR_NONE) { free(c); c = NULL; }
    if (out) *out = c;
    return ERR_NONE;
}

ErrorCode dispatchNext(const char *hrID, Complaint **out) {
    if (g_heap->size == 0) return ERR_QUEUE_EMPTY;
    Complaint *c = heapExtractMax(g_heap);
    c->status = ST_RESOLVED;
    appendAudit("RESOLVED", c, hrID, g_heap->size);
    if (archPush(c) != ERR_NONE) { free(c); c = NULL; }
    if (out) *out = c;
    return ERR_NONE;
}

const Complaint *peekNext(void) { return heapPeek(g_heap); }

static int cmpDesc(const void *a, const void *b) {
    return compareTickets(*(Complaint *const *)b, *(Complaint *const *)a);
}

/* Sorts a COPY of the pointers (live heap untouched): O(n log n). Rank = position in the full queue. */
int listQueueSorted(int typeFilter, int tierFilter, Complaint ***out, int **ranks) {
    int n = g_heap->size, count = 0;
    Complaint **arr = malloc((size_t)(n ? n : 1) * sizeof(Complaint *));
    int *rk = malloc((size_t)(n ? n : 1) * sizeof(int));
    *out = arr; if (ranks) *ranks = rk;
    if (!arr || !rk) { free(arr); free(rk); *out = NULL; if (ranks) *ranks = NULL; return 0; }
    memcpy(arr, g_heap->data, (size_t)n * sizeof(Complaint *));
    qsort(arr, (size_t)n, sizeof(Complaint *), cmpDesc);
    for (int i = 0; i < n; i++) {
        if (typeFilter >= 0 && (int)arr[i]->requestType != typeFilter) continue;
        if (tierFilter > 0 && arr[i]->positionTier != tierFilter) continue;
        arr[count] = arr[i];
        rk[count++] = i + 1;
    }
    if (!ranks) free(rk);
    return count;
}

int listBreaches(Complaint ***out) {
    int n = g_heap->size, count = 0;
    time_t now = scoringNow();
    Complaint **arr = malloc((size_t)(n ? n : 1) * sizeof(Complaint *));
    *out = arr;
    if (!arr) return 0;
    for (int i = 0; i < n; i++)
        if (secondsUntilDue(g_heap->data[i]->dueDate, now) < SLA_WARNING_SECONDS) arr[count++] = g_heap->data[i];
    qsort(arr, (size_t)count, sizeof(Complaint *), cmpDesc);
    return count;
}

int topK(int k, int typeFilter, int tierFilter, Complaint ***out, int **ranks) {
    int c = listQueueSorted(typeFilter, tierFilter, out, ranks);
    return c > k ? k : c;
}

int listByEmployee(const char *employeeID, Complaint ***out) {
    int count = 0;
    Complaint **arr = malloc((size_t)(g_heap->size + g_archCount + 1) * sizeof(Complaint *));
    *out = arr;
    if (!arr) return 0;
    for (int i = 0; i < g_heap->size; i++)
        if (strcmp(g_heap->data[i]->employeeID, employeeID) == 0) arr[count++] = g_heap->data[i];
    for (int i = 0; i < g_archCount; i++)
        if (strcmp(g_arch[i]->employeeID, employeeID) == 0) arr[count++] = g_arch[i];
    return count;
}

/* Recompute every urgency so old tickets rise over time (anti-starvation); O(n) */
int serviceRefreshScores(void) {
    time_t now = scoringNow();
    for (int i = 0; i < g_heap->size; i++) g_heap->data[i]->compositeScore = computeScore(g_heap->data[i], now);
    heapRebuild(g_heap);
    return g_heap->size;
}

void serviceCountBreaches(int *overdue, int *dueSoon) {
    time_t now = scoringNow();
    *overdue = 0; *dueSoon = 0;
    for (int i = 0; i < g_heap->size; i++) {
        long s = secondsUntilDue(g_heap->data[i]->dueDate, now);
        if (s < 0) (*overdue)++;
        else if (s < SLA_WARNING_SECONDS) (*dueSoon)++;
    }
}

int serviceQueueSize(void) { return g_heap->size; }
int serviceQueueCapacity(void) { return g_heap->capacity; }
int serviceArchiveCount(void) { return g_archCount; }
int serviceResolvedCount(void) {
    int n = 0;
    for (int i = 0; i < g_archCount; i++) if (g_arch[i]->status == ST_RESOLVED) n++;
    return n;
}
const Complaint *serviceArchiveAt(int i) { return g_arch[i]; }
const MaxHeap *serviceHeap(void) { return g_heap; }
const HashTable *serviceHash(void) { return g_hash; }
const char *errorMessageForCsv(ErrorCode e) { return errorMessage(e); }
