/* validators.h - pure input validation and error messages */
#ifndef VALIDATORS_H
#define VALIDATORS_H
#include "types.h"

int         validDate(int yyyymmdd);
int         validImportance(int v);
int         validTier(int v);
int         validTicketID(const char *id);
int         validName(const char *name);
const char *errorMessage(ErrorCode e);
const char *errorCodeName(ErrorCode e);
int         errorHttpStatus(ErrorCode e);

#endif
