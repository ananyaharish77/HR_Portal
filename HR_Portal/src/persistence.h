/* persistence.h - CSV load/save and the resolved audit log */
#ifndef PERSISTENCE_H
#define PERSISTENCE_H
#include <stddef.h>
#include "types.h"

void        persistenceSetDir(const char *dir);
const char *persistenceDir(void);
void        persistencePath(const char *name, char *buf, size_t size);   /* dir/name */
void        persistenceSetAutosave(int on);       /* off while a demo scenario is active */
int         persistenceAutosaveEnabled(void);
void        persistenceSetAuditEnabled(int on);   /* tests switch the log off */

int  loadTicketsCSV(const char *path, int *skipped);   /* rows loaded, or -1 if file missing */
int  saveTicketsCSV(const char *path);                 /* writes tmp file then renames; 0 = ok */
void persistenceAutosave(void);                        /* saves data/tickets.csv if enabled */

void appendAudit(const char *event, const Complaint *c, const char *actor, int queueSizeAfter);
int  readAuditLines(int n, char ***lines);             /* last n lines; free with freeLines */
void freeLines(char **lines, int n);

#endif
