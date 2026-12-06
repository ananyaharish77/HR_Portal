/* auth.c - demo-grade authentication (see README: production would use bcrypt/argon2 + HTTPS) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include "auth.h"

#define MAX_USERS    128
#define MAX_SESSIONS 64
#define SALT         "HRT26$"

typedef struct { char token[40]; char userID[MAX_ID_LEN]; char name[MAX_NAME_LEN]; Role role; int used; } Session;

static User    g_users[MAX_USERS];
static int     g_userCount = 0;
static Session g_sessions[MAX_SESSIONS];
static int     g_nextSlot = 0;
static int     g_seeded = 0;

const char *roleName(Role r) { return r == ROLE_HR ? "HR" : r == ROLE_EMPLOYEE ? "EMPLOYEE" : "NONE"; }

/* djb2 over salt+password, 64-bit */
void authHash(const char *password, char out[24]) {
    uint64_t h = 5381;
    const char *s;
    for (s = SALT; *s; s++) h = h * 33 + (unsigned char)*s;
    for (s = password; *s; s++) h = h * 33 + (unsigned char)*s;
    snprintf(out, 24, "%016llx", (unsigned long long)h);
}

int authLoadUsers(const char *path) {
    FILE *fp = fopen(path, "r");
    char line[256];
    int first = 1;
    g_userCount = 0;
    if (!fp) return -1;
    while (fgets(line, sizeof line, fp) && g_userCount < MAX_USERS) {
        char *f[4];
        int n = 0;
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (first) { first = 0; if (strncmp(line, "userID", 6) == 0) continue; }
        if (!line[0] || line[0] == '#') continue;
        f[n++] = line;
        for (char *p = line; *p && n < 4; p++) if (*p == ',') { *p = '\0'; f[n++] = p + 1; }
        if (n < 4) continue;
        User *u = &g_users[g_userCount];
        strncpy(u->userID, f[0], MAX_ID_LEN - 1);  u->userID[MAX_ID_LEN - 1] = '\0';
        strncpy(u->name, f[1], MAX_NAME_LEN - 1);  u->name[MAX_NAME_LEN - 1] = '\0';
        u->role = strcmp(f[2], "HR") == 0 ? ROLE_HR : ROLE_EMPLOYEE;
        strncpy(u->hash, f[3], sizeof u->hash - 1); u->hash[sizeof u->hash - 1] = '\0';
        g_userCount++;
    }
    fclose(fp);
    return g_userCount;
}

static void makeToken(char *t, size_t size) {
    if (!g_seeded) { srand((unsigned)time(NULL) ^ (unsigned)clock()); g_seeded = 1; }
    snprintf(t, size, "%08x%08x%08x%08x", (unsigned)rand(), (unsigned)rand(), (unsigned)rand(), (unsigned)rand());
}

int authLogin(const char *userID, const char *password, char *token, size_t tokenSize) {
    char h[24];
    authHash(password, h);
    for (int i = 0; i < g_userCount; i++) {
        if (strcmp(g_users[i].userID, userID) == 0 && strcmp(g_users[i].hash, h) == 0) {
            Session *s = &g_sessions[g_nextSlot];
            g_nextSlot = (g_nextSlot + 1) % MAX_SESSIONS;          /* oldest session is evicted */
            makeToken(s->token, sizeof s->token);
            strcpy(s->userID, g_users[i].userID);
            strcpy(s->name, g_users[i].name);
            s->role = g_users[i].role;
            s->used = 1;
            snprintf(token, tokenSize, "%s", s->token);
            return 1;
        }
    }
    return 0;
}

int authCheckSession(const char *token, Role *role, char *userID, char *name) {
    if (!token || !token[0]) return 0;
    for (int i = 0; i < MAX_SESSIONS; i++) {
        if (g_sessions[i].used && strcmp(g_sessions[i].token, token) == 0) {
            if (role) *role = g_sessions[i].role;
            if (userID) strcpy(userID, g_sessions[i].userID);
            if (name) strcpy(name, g_sessions[i].name);
            return 1;
        }
    }
    return 0;
}

void authLogout(const char *token) {
    for (int i = 0; i < MAX_SESSIONS; i++)
        if (g_sessions[i].used && strcmp(g_sessions[i].token, token) == 0) g_sessions[i].used = 0;
}
