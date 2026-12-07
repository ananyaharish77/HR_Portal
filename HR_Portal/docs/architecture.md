# Architecture

## Layers

```
Browser (HTML + CSS + JS)  <-- JSON over HTTP -->  routes.c (sockets, parsing, auth checks)
                                                      |
                                                  ticket_service.c  (business rules, validation)
                                                   /       |        \
                                              heap.c   hashtable.c  persistence.c
                                                   \       |
                                                    scoring.c (score + comparator)
```

Routes and the console call **only** `ticket_service`. They never touch the heap directly, so the heap/hash invariant
cannot be broken from outside.

## The one rule that keeps the structures in sync

`heap.c` contains a single function, `heapSwap(i, j)`, that exchanges two heap slots. After exchanging them it calls
`hashUpdateIndex` for both tickets. Every `heapifyUp`, `heapifyDown`, removal and extraction moves tickets only
through `heapSwap`, so `hash[ticketID].heapIndex == position in heap` always holds. `heapIsValid()` checks this
(plus heap order and counts) and is called throughout the tests.

## Ownership

* Pending tickets: heap-allocated `Complaint`, owned by the heap, indexed by the hash table.
* Resolved and withdrawn tickets: moved to a dynamic array (the archive) owned by `ticket_service`.
* Hash table nodes are created on insert and freed on remove. Hash tracks **pending tickets only**.

## Request flow (escalate a ticket)

1. Browser sends `PUT /api/ticket/T1010` with a Bearer token.
2. `routes.c` reads the request, `auth.c` checks the session and role (HR only).
3. `escalateTicket()` finds the ticket through the hash table in O(1), validates the new values, recomputes the score.
4. `heapUpdateKey()` runs heapifyUp or heapifyDown. Every swap updates the hash index.
5. `routes.c` returns the old and new rank as JSON; `persistence.c` autosaves tickets.csv.

## Persistence

* `tickets.csv` is written to `tickets.csv.tmp` and then renamed, so a crash cannot leave a half-written file.
* Autosave runs after every mutating request and on Ctrl+C.
* Demo scenarios switch autosave off, so they never overwrite real data. "Reset to baseline" reloads tickets.csv.

## Design choices worth defending

* **Hand-written HTTP server and JSON**: no dependencies, builds anywhere with just gcc and make.
* **Single-threaded server**: one request at a time, so no locks are needed and the invariants are easy to reason about.
* **Pointers in the heap array**: a swap moves one pointer, and the hash table can find a ticket by index.
* **Score recomputed on demand**: urgency depends on today's date, so "Refresh scores" recomputes all scores and does an O(n) bottom-up heapify.
