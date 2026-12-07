/* auth.h - users.csv login and in-memory sessions */
#ifndef AUTH_H
#define AUTH_H
#include <stddef.h>
#include "types.h"

typedef enum { ROLE_NONE = 0, ROLE_EMPLOYEE, ROLE_HR } Role;

typedef struct {
    char userID[MAX_ID_LEN];
    char name[MAX_NAME_LEN];
    Role role;
    char hash[24];
} User;

void authHash(const char *password, char out[24]);       /* salted 64-bit djb2, 16 hex chars */
int  authLoadUsers(const char *path);                    /* users loaded, or -1 if file missing */
int  authLogin(const char *userID, const char *password, char *token, size_t tokenSize);   /* 1 = ok */
int  authCheckSession(const char *token, Role *role, char *userID, char *name);            /* 1 = valid */
void authLogout(const char *token);
const char *roleName(Role r);

#endif
