/* test_heap.c - order, doubling, removal from the middle, key updates; invariant after every op */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "heap.h"
#include "scoring.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static Complaint *mk(int n, int score, int due) {
    Complaint *c = calloc(1, sizeof *c);
    snprintf(c->ticketID, MAX_ID_LEN, "T%d", n);
    c->compositeScore = score; c->dueDate = due; c->timestamp = n;
    return c;
}

int main(void) {
    HashTable *ht = hashCreate(HASH_BUCKETS);
    MaxHeap *h = heapCreate(2, ht);          /* tiny start to force doubling */
    CHECK(heapPeek(h) == NULL && heapExtractMax(h) == NULL);

    int scores[] = { 50, 90, 20, 70, 70, 120, 10, 60, 85, 40 };
    for (int i = 0; i < 10; i++) {
        CHECK(heapInsert(h, mk(i + 1, scores[i], 20261201 + i)) == ERR_NONE);
        CHECK(heapIsValid(h));
    }
    CHECK(h->capacity >= 10 && h->capacity == 16);   /* 2 -> 4 -> 8 -> 16 */
    Complaint *dupe = mk(3, 99, 20261201);
    CHECK(heapInsert(h, dupe) == ERR_DUPLICATE);   /* hash rejects dup ID; caller keeps ownership */
    free(dupe);
    CHECK(h->size == 10 && heapIsValid(h));
    CHECK(heapPeek(h)->compositeScore == 120);

    /* update key: raise then lower */
    HashNode *n = hashSearch(ht, "T7");
    h->data[n->heapIndex]->compositeScore = 500;
    heapUpdateKey(h, n->heapIndex);
    CHECK(heapIsValid(h) && strcmp(heapPeek(h)->ticketID, "T7") == 0);
    n = hashSearch(ht, "T7");
    h->data[n->heapIndex]->compositeScore = 1;
    heapUpdateKey(h, n->heapIndex);
    CHECK(heapIsValid(h) && strcmp(heapPeek(h)->ticketID, "T7") != 0);

    /* remove from the middle */
    Complaint *gone = NULL;
    n = hashSearch(ht, "T4");
    CHECK(heapRemoveAt(h, n->heapIndex, &gone) == ERR_NONE && strcmp(gone->ticketID, "T4") == 0);
    CHECK(!hashSearch(ht, "T4") && heapIsValid(h));
    free(gone);
    CHECK(heapRemoveAt(h, 99, NULL) == ERR_NOT_FOUND);

    /* extract everything in order */
    int prev = 1 << 30, count = 0;
    Complaint *c;
    while ((c = heapExtractMax(h)) != NULL) {
        CHECK(c->compositeScore <= prev);
        prev = c->compositeScore;
        free(c);
        count++;
        CHECK(heapIsValid(h));
    }
    CHECK(count == 9 && h->size == 0 && ht->count == 0);

    /* random stress */
    srand(42);
    for (int i = 0; i < 2000; i++) heapInsert(h, mk(i + 100, rand() % 140, 20261201 + rand() % 28));
    CHECK(heapIsValid(h));
    for (int i = 0; i < 1000; i++) {
        if (rand() % 2) { Complaint *x; heapRemoveAt(h, rand() % h->size, &x); free(x); }
        else { int idx = rand() % h->size; h->data[idx]->compositeScore = rand() % 140; heapUpdateKey(h, idx); }
        CHECK(heapIsValid(h));
    }
    heapFree(h, 1);
    hashFree(ht);

    printf(fails ? "heap: %d failure(s)\n" : "heap: all checks passed\n", fails);
    return fails ? 1 : 0;
}
