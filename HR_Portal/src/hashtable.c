/* hashtable.c - separate chaining with linked lists */
#include <stdlib.h>
#include <string.h>
#include "hashtable.h"

HashTable *hashCreate(int buckets) {
    HashTable *t = malloc(sizeof *t);
    if (!t) return NULL;
    t->buckets = calloc((size_t)buckets, sizeof(HashNode *));
    if (!t->buckets) { free(t); return NULL; }
    t->bucketCount = buckets;
    t->count = 0;
    return t;
}

/* h = h*31 + c, then modulo bucket count; O(length of id) */
unsigned hashFunc(const char *id, int m) {
    unsigned h = 0;
    while (*id) h = h * 31u + (unsigned char)*id++;
    return h % (unsigned)m;
}

/* O(1) average */
HashNode *hashSearch(const HashTable *t, const char *id) {
    for (HashNode *n = t->buckets[hashFunc(id, t->bucketCount)]; n; n = n->next)
        if (strcmp(n->ticketID, id) == 0) return n;
    return NULL;
}

/* Inserts at head of chain. Returns 0 on duplicate or allocation failure. O(1) average */
int hashInsert(HashTable *t, const char *id, int idx) {
    if (hashSearch(t, id)) return 0;
    HashNode *n = malloc(sizeof *n);
    if (!n) return 0;
    strncpy(n->ticketID, id, MAX_ID_LEN - 1);
    n->ticketID[MAX_ID_LEN - 1] = '\0';
    n->heapIndex = idx;
    unsigned b = hashFunc(id, t->bucketCount);
    n->next = t->buckets[b];
    t->buckets[b] = n;
    t->count++;
    return 1;
}

int hashUpdateIndex(HashTable *t, const char *id, int idx) {
    HashNode *n = hashSearch(t, id);
    if (!n) return 0;
    n->heapIndex = idx;
    return 1;
}

/* Unlinks from head, middle or tail of chain. O(1) average */
int hashRemove(HashTable *t, const char *id) {
    unsigned b = hashFunc(id, t->bucketCount);
    HashNode *prev = NULL;
    for (HashNode *n = t->buckets[b]; n; prev = n, n = n->next) {
        if (strcmp(n->ticketID, id) == 0) {
            if (prev) prev->next = n->next; else t->buckets[b] = n->next;
            free(n);
            t->count--;
            return 1;
        }
    }
    return 0;
}

void hashFree(HashTable *t) {
    if (!t) return;
    for (int i = 0; i < t->bucketCount; i++) {
        HashNode *n = t->buckets[i];
        while (n) { HashNode *nx = n->next; free(n); n = nx; }
    }
    free(t->buckets);
    free(t);
}

int hashLongestChain(const HashTable *t) {
    int best = 0;
    for (int i = 0; i < t->bucketCount; i++) {
        int len = 0;
        for (HashNode *n = t->buckets[i]; n; n = n->next) len++;
        if (len > best) best = len;
    }
    return best;
}

double hashLoadFactor(const HashTable *t) { return (double)t->count / t->bucketCount; }
