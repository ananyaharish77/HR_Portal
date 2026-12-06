/* heap.h - dynamic-array Max-Heap of Complaint pointers, synchronised with a HashTable */
#ifndef HEAP_H
#define HEAP_H
#include "types.h"
#include "hashtable.h"

typedef struct {
    Complaint **data;
    int size;
    int capacity;
    HashTable *index;     /* ticketID -> heapIndex, kept in sync by heapSwap */
} MaxHeap;

MaxHeap   *heapCreate(int capacity, HashTable *index);
ErrorCode  heapInsert(MaxHeap *h, Complaint *c);
Complaint *heapPeek(const MaxHeap *h);
Complaint *heapExtractMax(MaxHeap *h);
ErrorCode  heapRemoveAt(MaxHeap *h, int idx, Complaint **out);
int        heapUpdateKey(MaxHeap *h, int idx);     /* re-balance after a score change; returns new index */
void       heapRebuild(MaxHeap *h);                /* O(n) bottom-up heapify (after bulk score refresh) */
int        heapIsValid(const MaxHeap *h);          /* heap order + hash index invariant */
void       heapFree(MaxHeap *h, int freeTickets);

#endif
