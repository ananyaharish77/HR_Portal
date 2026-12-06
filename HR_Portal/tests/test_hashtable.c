/* test_hashtable.c - duplicates, collisions, chain removal */
#include <stdio.h>
#include <string.h>
#include "hashtable.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void) {
    HashTable *t = hashCreate(1);          /* one bucket: everything collides */
    CHECK(hashInsert(t, "T1", 0));
    CHECK(hashInsert(t, "T2", 1));
    CHECK(hashInsert(t, "T3", 2));
    CHECK(!hashInsert(t, "T2", 9));        /* duplicate rejected */
    CHECK(t->count == 3 && hashLongestChain(t) == 3);
    CHECK(hashSearch(t, "T2")->heapIndex == 1);
    CHECK(hashUpdateIndex(t, "T2", 7) && hashSearch(t, "T2")->heapIndex == 7);
    CHECK(!hashUpdateIndex(t, "T9", 1));
    CHECK(hashRemove(t, "T3"));            /* head of chain (last inserted) */
    CHECK(hashRemove(t, "T1"));            /* tail */
    CHECK(hashRemove(t, "T2"));            /* only node */
    CHECK(!hashRemove(t, "T2"));
    CHECK(t->count == 0 && !hashSearch(t, "T1"));
    hashInsert(t, "A", 0); hashInsert(t, "B", 1); hashInsert(t, "C", 2);
    CHECK(hashRemove(t, "B"));             /* middle */
    CHECK(hashSearch(t, "A") && hashSearch(t, "C") && !hashSearch(t, "B"));
    hashFree(t);

    HashTable *big = hashCreate(HASH_BUCKETS);
    char id[16];
    for (int i = 0; i < 1000; i++) { snprintf(id, sizeof id, "T%d", i + 1000); CHECK(hashInsert(big, id, i)); }
    for (int i = 0; i < 1000; i++) { snprintf(id, sizeof id, "T%d", i + 1000); CHECK(hashSearch(big, id)->heapIndex == i); }
    CHECK(hashLoadFactor(big) > 30.0);
    hashFree(big);

    printf(fails ? "hashtable: %d failure(s)\n" : "hashtable: all checks passed\n", fails);
    return fails ? 1 : 0;
}
