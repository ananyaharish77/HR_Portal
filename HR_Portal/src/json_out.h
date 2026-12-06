/* json_out.h - tiny dependency-free JSON writer and flat-object reader */
#ifndef JSON_OUT_H
#define JSON_OUT_H
#include <stddef.h>
#include "types.h"

typedef struct { char *buf; size_t len, cap; } JsonBuf;

void jbInit(JsonBuf *b);
void jbFree(JsonBuf *b);
void jbAppend(JsonBuf *b, const char *s);
void jbPrintf(JsonBuf *b, const char *fmt, ...);
void jbString(JsonBuf *b, const char *s);                 /* quoted + escaped */

void jbTicket(JsonBuf *b, const Complaint *c, int rank);  /* one ticket object */
void jbTicketList(JsonBuf *b, Complaint **arr, int n, const int *ranks);   /* ranks may be NULL */
void jbHeap(JsonBuf *b);                                  /* heap nodes + hash buckets for the visualiser */
void jbError(JsonBuf *b, ErrorCode e);                    /* {"ok":false,...} */

int  jsonGetString(const char *json, const char *key, char *out, size_t size);   /* 1 if found */
int  jsonGetInt(const char *json, const char *key, int *out);                    /* 1 if found and numeric */

#endif
