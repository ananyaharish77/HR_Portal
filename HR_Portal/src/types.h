/* types.h - shared data types (no functions) */
#ifndef TYPES_H
#define TYPES_H

#include <time.h>
#include "config.h"

typedef enum { REQ_COMPLIANCE = 0, REQ_PAYROLL, REQ_BENEFITS, REQ_IT, REQ_LEAVE, REQ_COUNT } RequestType;
typedef enum { ST_PENDING = 0, ST_RESOLVED, ST_WITHDRAWN } Status;

typedef enum {
    ERR_NONE = 0, ERR_EMPTY, ERR_DUPLICATE, ERR_NOT_FOUND, ERR_INVALID_DATE,
    ERR_INVALID_SEVERITY, ERR_INVALID_TIER, ERR_INVALID_TYPE, ERR_INVALID_NAME,
    ERR_INVALID_ID, ERR_QUEUE_EMPTY, ERR_FORBIDDEN, ERR_UNAUTHORIZED, ERR_MEMORY,
    ERR_IO, ERR_BAD_REQUEST, ERR_NOT_PENDING
} ErrorCode;

typedef struct {
    char        ticketID[MAX_ID_LEN];
    char        employeeID[MAX_ID_LEN];
    char        employeeName[MAX_NAME_LEN];
    int         positionTier;     /* 1 Intern .. 5 Executive */
    RequestType requestType;
    int         importance;       /* 1..5 */
    int         dueDate;          /* YYYYMMDD */
    long        timestamp;        /* submission time, Unix seconds */
    Status      status;
    int         compositeScore;
    char        description[MAX_DESC_LEN];
} Complaint;

#endif
