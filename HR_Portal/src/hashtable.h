/* hashtable.h - chained hash table: ticketID -> heapIndex */
#ifndef HASHTABLE_H
#define HASHTABLE_H
#include "types.h"

typedef struct HashNode {
    char ticketID[MAX_ID_LEN];
    int  heapIndex;
    struct HashNode *next;
} HashNode;

typedef struct {
    HashNode **buckets;
    int bucketCount;
    int count;
} HashTable;

HashTable *hashCreate(int buckets);
unsigned   hashFunc(const char *id, int m);           /* polynomial rolling hash */
int        hashInsert(HashTable *t, const char *id, int idx);   /* 0 if duplicate / error */
HashNode  *hashSearch(const HashTable *t, const char *id);
int        hashUpdateIndex(HashTable *t, const char *id, int idx);
int        hashRemove(HashTable *t, const char *id);
void       hashFree(HashTable *t);
int        hashLongestChain(const HashTable *t);
double     hashLoadFactor(const HashTable *t);

#endif
