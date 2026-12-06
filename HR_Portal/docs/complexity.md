# Complexity analysis

n = pending tickets, b = hash buckets (31, fixed).

| Operation | Time | How |
|---|---|---|
| Submit ticket (insert) | O(log n) amortised | hash insert O(1) + heapifyUp; array doubling is amortised O(1) |
| Peek next urgent | O(1) | `data[0]` |
| Dispatch next urgent | O(log n) | swap root with last, heapifyDown |
| Find ticket by ID | O(1) average | hash lookup then direct array access |
| Escalate / modify | O(1) + O(log n) | hash lookup, rescore, heapifyUp or heapifyDown |
| Withdraw ticket | O(1) + O(log n) | hash lookup, swap with last, re-heapify, hash remove |
| Duplicate ID check | O(1) average | hash lookup (pending) + archive scan (resolved only) |
| Refresh all scores | O(n) | recompute + bottom-up heapify |
| SLA breach view | O(n) | linear scan, then sort the matches |
| Live queue view | O(n log n) | sort a **copy** of the pointer array; live heap untouched |
| Top-K report | O(n log n) | same sorted copy, truncated to K |
| Queue rank of one ticket | O(n) | count tickets that outrank it |

## Honest notes (good viva material)

* A heap is only partially ordered, so a ticket's exact rank costs O(n). The O(1) claim is for **lookup**, not for rank display.
* The hash table has a fixed 31 buckets. With very many tickets the chains grow; a production version would rehash when the load factor passes about 0.75. The visualiser shows the load factor and longest chain.
* Looking up an already-resolved ticket scans the archive linearly, O(archive size). Pending tickets, the hot path, are O(1).

## Comparison with alternatives

| Structure | Insert | Dispatch top | Search / escalate by ID |
|---|---|---|---|
| Unsorted array / list | O(1) | O(n) | O(n) |
| Sorted array | O(n) | O(1) | O(log n) search, O(n) update |
| Max-Heap alone | O(log n) | O(log n) | O(n) |
| **Max-Heap + Hash Table (ours)** | O(log n) | O(log n) | **O(1) lookup + O(log n) update** |

## Score range

Minimum 5x1 + 4x2 + 3x1 + 6x1 = 22. Maximum 5x5 + 4x10 + 3x5 + 6x10 = 140.
Priority labels: Critical 100 and above, High 75 to 99, Medium 50 to 74, Low below 50.
