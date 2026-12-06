# HR Triage Engine

An HR complaint triage system written in C. Complaints are ranked by a **Composite Priority Score**
instead of first-in-first-out, using a hand-coded **Max-Heap** indexed by a hand-coded **Chained Hash Table**.
A built-in web server gives two portals: **Employee** and **HR**.

```
Priority Score = 5 x Importance + 4 x RequestType + 3 x PositionTier + 6 x DueDateUrgency
```

## Quick start

```bash
make            # builds build/hrtriage (web server) and build/hrconsole (CLI)
make test       # unit tests, including a 10,000-operation stress test
./build/hrtriage
```
Open **http://localhost:8000**.

Run it from the `HR_Portal` folder (it looks for `data/` and `web/` there), or pass `--data DIR --web DIR`.
Options: `--port 8080`, `--lan` (allow other devices on your network; there is no HTTPS, so use trusted networks only).

### Windows with VS Code (no WSL needed)

1. Install a C compiler: open PowerShell and run `winget install BrechtSanders.WinLibs.POSIX.UCRT`, then close and reopen VS Code.
   (Alternative: install MSYS2 from msys2.org, run `pacman -S mingw-w64-ucrt-x86_64-gcc` in its UCRT64 terminal, and add `C:\msys64\ucrt64\bin` to your PATH.)
2. Check it worked: in the VS Code terminal run `gcc --version`.
3. In VS Code choose **File > Open Folder** and select `HR_Portal`.
4. Press **Ctrl+Shift+B** to build (runs `build.bat`), then **Terminal > Run Task > Run server**, or type `.\run.bat`.
5. Open http://localhost:8000 in your browser. Press Ctrl+C in the terminal to stop.

Tip: if PowerShell refuses to run `.bat` files, use `cmd /c build.bat`.

## Demo accounts

| Role | User ID | Password |
|---|---|---|
| Employee | E101 ... E106 | emp@101 ... emp@106 |
| HR | HR01 | hr@123 |
| HR | HR02 | hr@456 |

## What you can do

**Employee portal:** submit a complaint (instant score and queue position), track a ticket with a live SLA countdown, see your own tickets, withdraw a ticket.

**HR portal:** dashboard with the next urgent ticket and a one-click dispatch; live ranked queue with filters; escalate or modify a ticket and watch it move; SLA breach view; Top-K report; audit log; **Scenario lab** with 12 presets; **Heap visualiser** drawing the heap tree next to the hash buckets.

## Console fallback

`./build/hrconsole` runs the same engine as a menu-driven program, with no browser. Use it if the web demo ever fails.

## Data files

* `data/tickets.csv`: live tickets, saved after every change and on Ctrl+C. Dates may be written `+N` or `-N` (days from today) when you hand-edit demo data; the server converts them to real dates on load.
* To restore the original 18 sample tickets: copy `data/scenarios/s01_normal_monday.csv` over `data/tickets.csv`.
* `data/resolved_audit.log`: one line per resolved or withdrawn ticket.
* Scenario runs use demo data in memory only and **never overwrite tickets.csv**. Use "Reset to baseline" to return.

## Testing and debugging

```bash
make test       # scoring, hash table, heap, service layer
make debug      # same, rebuilt with AddressSanitizer + UBSan (finds leaks and bad frees)
```

## Project notes

* Pure C11. No C++ and no STL. No third-party libraries: the HTTP server and JSON helpers are in `routes.c` and `json_out.c`.
* The server is single-threaded (one request at a time), so the heap needs no locking.
* Authentication is demo grade: a salted 64-bit djb2 hash and in-memory session tokens. A production system would use bcrypt or argon2 over HTTPS.
* See `docs/` for architecture, complexity analysis and viva notes.
