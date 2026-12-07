/* validators.c */
#include <ctype.h>
#include <string.h>
#include "validators.h"

static int isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

/* month 1-12, valid day for that month, leap years handled */
int validDate(int d) {
    int y = d / 10000, m = (d / 100) % 100, day = d % 100;
    static const int dim[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (y < 2000 || y > 2100 || m < 1 || m > 12 || day < 1) return 0;
    int max = dim[m - 1] + (m == 2 && isLeap(y));
    return day <= max;
}

int validImportance(int v) { return v >= 1 && v <= 5; }
int validTier(int v) { return v >= 1 && v <= 5; }

/* 'T' followed by 1..10 digits */
int validTicketID(const char *id) {
    size_t n = id ? strlen(id) : 0;
    if (n < 2 || n > 11 || id[0] != 'T') return 0;
    for (size_t i = 1; i < n; i++) if (!isdigit((unsigned char)id[i])) return 0;
    return 1;
}

/* non-empty, letters/spaces/.'- only, shorter than MAX_NAME_LEN */
int validName(const char *s) {
    if (!s) return 0;
    size_t n = strlen(s);
    int letters = 0;
    if (n == 0 || n >= MAX_NAME_LEN) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (isalpha(c)) letters++;
        else if (c != ' ' && c != '.' && c != '\'' && c != '-') return 0;
    }
    return letters > 0;
}

const char *errorMessage(ErrorCode e) {
    switch (e) {
        case ERR_NONE:             return "OK";
        case ERR_EMPTY:            return "A required field is empty.";
        case ERR_DUPLICATE:        return "A ticket with this ID already exists.";
        case ERR_NOT_FOUND:        return "No ticket found with that ID.";
        case ERR_INVALID_DATE:     return "Due date is invalid or already past. Use a real calendar date.";
        case ERR_INVALID_SEVERITY: return "Importance must be a whole number from 1 to 5.";
        case ERR_INVALID_TIER:     return "Position tier must be a whole number from 1 to 5.";
        case ERR_INVALID_TYPE:     return "Unknown request type.";
        case ERR_INVALID_NAME:     return "Name must contain letters and may only use spaces, dots, hyphens or apostrophes.";
        case ERR_INVALID_ID:       return "Ticket ID must look like T1001.";
        case ERR_QUEUE_EMPTY:      return "The queue is empty. There is nothing to dispatch.";
        case ERR_FORBIDDEN:        return "You do not have permission to do this.";
        case ERR_UNAUTHORIZED:     return "Please sign in first.";
        case ERR_MEMORY:           return "The server ran out of memory.";
        case ERR_IO:               return "A file could not be read or written.";
        case ERR_BAD_REQUEST:      return "The request is missing fields or is malformed.";
        case ERR_NOT_PENDING:      return "This ticket is no longer pending.";
    }
    return "Unknown error.";
}

const char *errorCodeName(ErrorCode e) {
    static const char *n[] = { "OK", "ERR_EMPTY", "ERR_DUPLICATE", "ERR_NOT_FOUND", "ERR_INVALID_DATE",
        "ERR_INVALID_SEVERITY", "ERR_INVALID_TIER", "ERR_INVALID_TYPE", "ERR_INVALID_NAME", "ERR_INVALID_ID",
        "ERR_QUEUE_EMPTY", "ERR_FORBIDDEN", "ERR_UNAUTHORIZED", "ERR_MEMORY", "ERR_IO", "ERR_BAD_REQUEST",
        "ERR_NOT_PENDING" };
    return n[e];
}

int errorHttpStatus(ErrorCode e) {
    switch (e) {
        case ERR_NONE: return 200;
        case ERR_NOT_FOUND: return 404;
        case ERR_FORBIDDEN: return 403;
        case ERR_UNAUTHORIZED: return 401;
        case ERR_DUPLICATE: case ERR_NOT_PENDING: case ERR_QUEUE_EMPTY: return 409;
        case ERR_MEMORY: case ERR_IO: return 500;
        default: return 400;
    }
}
