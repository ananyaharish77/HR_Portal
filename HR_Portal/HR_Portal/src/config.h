/* config.h - compile-time constants and score weights */
#ifndef CONFIG_H
#define CONFIG_H

#define INITIAL_HEAP_CAPACITY 16
#define HASH_BUCKETS          31      /* prime number of buckets */
#define MAX_ID_LEN            16
#define MAX_NAME_LEN          64
#define MAX_DESC_LEN          256

#define SERVER_PORT           8000
#define DEFAULT_DATA_DIR      "data"
#define DEFAULT_WEB_DIR       "web"

/* Priority Score = W_IMPORTANCE*Importance + W_REQTYPE*RequestType
 *                + W_POSITION*PositionTier + W_DUE*DueDateUrgency */
#define W_IMPORTANCE 5
#define W_REQTYPE    4
#define W_POSITION   3
#define W_DUE        6

#define SLA_WARNING_SECONDS 86400     /* "due soon" window = 24 hours */

#endif
