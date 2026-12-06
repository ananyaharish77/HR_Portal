/* heap.c - binary Max-Heap built from scratch */
#include <stdlib.h>
#include "heap.h"
#include "scoring.h"

MaxHeap *heapCreate(int capacity, HashTable *index) {
    MaxHeap *h = malloc(sizeof *h);
    if (!h) return NULL;
    h->data = malloc((size_t)capacity * sizeof(Complaint *));
    if (!h->data) { free(h); return NULL; }
    h->size = 0;
    h->capacity = capacity;
    h->index = index;
    return h;
}

/* THE coupling rule: the only place two heap slots exchange, and it
 * updates the hash index for both tickets. O(1) average */
static void heapSwap(MaxHeap *h, int i, int j) {
    Complaint *t = h->data[i];
    h->data[i] = h->data[j];
    h->data[j] = t;
    hashUpdateIndex(h->index, h->data[i]->ticketID, i);
    hashUpdateIndex(h->index, h->data[j]->ticketID, j);
}

/* O(log n); returns final index */
static int heapifyUp(MaxHeap *h, int i) {
    while (i > 0) {
        int p = (i - 1) / 2;
        if (compareTickets(h->data[i], h->data[p]) > 0) { heapSwap(h, i, p); i = p; }
        else break;
    }
    return i;
}

/* O(log n); returns final index */
static int heapifyDown(MaxHeap *h, int i) {
    for (;;) {
        int l = 2 * i + 1, r = l + 1, best = i;
        if (l < h->size && compareTickets(h->data[l], h->data[best]) > 0) best = l;
        if (r < h->size && compareTickets(h->data[r], h->data[best]) > 0) best = r;
        if (best == i) break;
        heapSwap(h, i, best);
        i = best;
    }
    return i;
}

/* Doubles capacity with realloc when full. O(log n) amortised */
ErrorCode heapInsert(MaxHeap *h, Complaint *c) {
    if (h->size == h->capacity) {
        int newCap = h->capacity * 2;
        Complaint **nd = realloc(h->data, (size_t)newCap * sizeof(Complaint *));
        if (!nd) return ERR_MEMORY;
        h->data = nd;
        h->capacity = newCap;
    }
    if (!hashInsert(h->index, c->ticketID, h->size)) return ERR_DUPLICATE;
    h->data[h->size++] = c;
    heapifyUp(h, h->size - 1);
    return ERR_NONE;
}

/* O(1) */
Complaint *heapPeek(const MaxHeap *h) { return h->size ? h->data[0] : NULL; }

/* Swap with last, shrink, re-balance in whichever direction is needed. O(log n) */
ErrorCode heapRemoveAt(MaxHeap *h, int idx, Complaint **out) {
    if (idx < 0 || idx >= h->size) return ERR_NOT_FOUND;
    Complaint *target = h->data[idx];
    int last = h->size - 1;
    if (idx != last) heapSwap(h, idx, last);
    h->size--;
    hashRemove(h->index, target->ticketID);
    if (idx < h->size) {
        int j = heapifyUp(h, idx);
        if (j == idx) heapifyDown(h, idx);
    }
    if (out) *out = target;
    return ERR_NONE;
}

/* O(log n) */
Complaint *heapExtractMax(MaxHeap *h) {
    Complaint *c = NULL;
    if (h->size == 0) return NULL;
    heapRemoveAt(h, 0, &c);
    return c;
}

/* O(log n): after the ticket's score changed, move it up or down */
int heapUpdateKey(MaxHeap *h, int idx) {
    int j = heapifyUp(h, idx);
    if (j == idx) j = heapifyDown(h, idx);
    return j;
}

/* O(n) */
void heapRebuild(MaxHeap *h) {
    for (int i = h->size / 2 - 1; i >= 0; i--) heapifyDown(h, i);
}

/* Debug invariant check, O(n): heap order, hash count and every ticket's stored index */
int heapIsValid(const MaxHeap *h) {
    if (h->index->count != h->size) return 0;
    for (int i = 0; i < h->size; i++) {
        if (i > 0 && compareTickets(h->data[(i - 1) / 2], h->data[i]) < 0) return 0;
        HashNode *n = hashSearch(h->index, h->data[i]->ticketID);
        if (!n || n->heapIndex != i) return 0;
    }
    return 1;
}

void heapFree(MaxHeap *h, int freeTickets) {
    if (!h) return;
    if (freeTickets) for (int i = 0; i < h->size; i++) free(h->data[i]);
    free(h->data);
    free(h);
}
