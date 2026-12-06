# Viva notes: 20 likely questions

**1. What problem does this solve?**
FIFO ticket queues treat a harassment complaint and a leave question the same. We rank by a composite score so the most urgent case is always first.

**2. How is the score calculated?**
5 x Importance + 4 x RequestType + 3 x PositionTier + 6 x DueDateUrgency. Request type weights: Compliance 10, Payroll 8, Benefits 6, IT 5, Leave 2. Urgency is 10 when overdue down to 1 when due in over 30 days. The weights are `#define`s in `config.h`.

**3. What happens when two tickets have the same score?**
`compareTickets` breaks ties by earlier due date, then earlier submission time, then smaller ID. The result is deterministic and no ticket starves behind an identical one. Scenario 5 demonstrates it.

**4. Why a heap and not a sorted array?**
A sorted array needs O(n) shifting on every insert or escalation. The heap gives O(log n) for both and O(1) for peek.

**5. Why do you also need a hash table?**
A heap cannot search by ID; that is O(n). The hash table maps ticketID to its current heap index, so escalation and withdrawal start with an O(1) lookup.

**6. How do the two structures stay consistent?**
Every swap goes through one function, `heapSwap`, which updates the hash index for both tickets. `heapIsValid` verifies the invariant and the tests run it after every operation.

**7. How does withdrawing from the middle work?**
Find the index through the hash, swap that slot with the last element, shrink the heap, remove the hash entry, then re-heapify. The replacement may need to go up or down, so we try heapifyUp first and heapifyDown if it did not move. Scenario 8 shows it.

**8. How does the array grow?**
When full, `realloc` doubles the capacity. Insert is amortised O(log n). Scenario 10 shows capacity going from 16 to 64.

**9. How do you handle collisions?**
Separate chaining: each bucket is a linked list. Insert at the head, search and remove walk the chain. The hash is a polynomial rolling hash (h = h x 31 + c) modulo 31 buckets.

**10. What is the load factor and does it matter?**
Tickets divided by buckets. With fixed buckets, chains grow as the queue grows. A production version would rehash above about 0.75. The visualiser shows the load factor and longest chain.

**11. Is looking up a ticket's rank O(1)?**
No. Lookup is O(1) but the exact rank means counting tickets that outrank it, which is O(n), because a heap is only partially ordered. The live queue page sorts a copy once in O(n log n).

**12. How do old low-priority tickets avoid starvation?**
Urgency depends on days left, so scores rise as deadlines approach. "Refresh scores" recomputes everything and rebuilds the heap bottom-up in O(n). The tie-break also favours earlier deadlines.

**13. Why is there no cJSON or Mongoose?**
We wanted zero dependencies so it builds anywhere with gcc and make, and so the whole system is our own code. `routes.c` is a small HTTP/1.1 server over sockets and `json_out.c` is a small JSON writer and reader.

**14. Why is the server single-threaded?**
One request at a time means the heap and hash need no locking. For an HR desk this is plenty, and it makes the invariants simple.

**15. How do you protect data from corruption?**
CSV is written to a `.tmp` file and renamed. Rows are validated on load; bad rows are skipped and counted. Demo scenarios never overwrite the live file.

**16. How is security handled?**
Sessions use random tokens, passwords are salted hashes, and every route checks role and ownership (employees can only see and withdraw their own tickets). It is demo grade: no HTTPS, and djb2 is not a password hash. Production would use bcrypt or argon2 over TLS.

**17. What edge cases are covered?**
Empty-queue dispatch, duplicate ID, invalid or past date (leap years handled), importance or tier out of range, unknown ID, wrong owner, malloc failure, malformed CSV rows. Scenario 11 runs them live.

**18. How did you test it?**
Unit tests for scoring, hash and heap, and a service test with 10,000 random operations checking the invariant. Everything also runs under AddressSanitizer and UBSan, and the web UI was exercised end to end in a real browser.

**19. What would you improve next?**
Rehashing, a hash index for the archive, a thread-per-request server with locks, TLS, stronger password hashing, per-department queues, and email notifications.

**20. What is the memory model?**
Pending tickets live on the heap (malloc) and are owned by the Max-Heap; resolved ones move to an archive array. Hash nodes are malloc'd on insert and freed on remove. Shutdown frees everything, and the sanitizer build confirms there are no leaks.
