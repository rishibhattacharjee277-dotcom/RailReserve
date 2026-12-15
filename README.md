# RailReserve — Train Ticket & Waiting List Simulator (C11 DSA Backend)

A full-stack Data Structures & Algorithms project built with a **pure C11 backend** (Winsock2 / POSIX sockets) and a **vanilla HTML5, CSS3, and JavaScript** frontend. Includes both a local web server (`RailReserve.exe`) and a menu-driven console CLI (`RailReserveCLI.exe`).

## Data Structures Implemented (`backend/dsa.h` & `backend/dsa.c`)

| Data Structure | Role in Simulator | Key Operations & Complexity |
| :--- | :--- | :--- |
| **Static Array (`Seat seats[MAX_SEATS]`)** | Direct-indexed coach seat map storing berth type, occupancy, and PNR | Seat lookup & release: **O(1)**; Berth search: **O(S)** |
| **Singly Linked List (`ConfirmedNode`)** | Dynamic list of confirmed tickets per train | Insert confirmed ticket, traverse chart, delete on cancel: **O(n)** |
| **Linked FIFO Queue (`WaitlistQueue`)** | Strict First-In-First-Out waiting list with `front` and `rear` pointers | `enqueue` when full: **O(1)**; `dequeue` WL-1 promotion: **O(1)**; Mid-queue cancel: **O(n)** |
| **Hash Table with Separate Chaining (`pnr_table[101]`)** | Instant PNR status lookup (`hash(pnr) = pnr % 101`) | Insert & Lookup PNR: **O(1)** average |
| **LIFO Stack (`LogNode *log_top`)** | Live operation & promotion audit trail (most recent first) | Push event: **O(1)** |

## Quick Start (Windows PowerShell in VS Code)

1. Extract `TrainTicketSimulator_DSA_C.zip` and open the `TrainTicketSimulator` folder in VS Code.
2. Open the PowerShell terminal (`Ctrl + ~`) and compile:
   ```powershell
   gcc -std=c11 -O2 -Wall -Wextra backend/server.c backend/dsa.c -o RailReserve.exe -lws2_32
   ```
   *(Or simply run `.\build.ps1` to compile both the web server and console CLI.)*
3. Start the C backend server:
   ```powershell
   .\RailReserve.exe
   ```
4. Open **`http://localhost:8080`** in your browser.

### Running the Console CLI (Optional Lab Demo)
```powershell
gcc -std=c11 -O2 -Wall -Wextra backend/cli.c backend/dsa.c -o RailReserveCLI.exe
.\RailReserveCLI.exe
```

## REST API Endpoints (Served Directly from C)
- `GET /api/state` — Full JSON snapshot of trains, seat arrays, confirmed lists, waiting list queues, and LIFO log stack.
- `POST /api/book` — Books a seat or enqueues into the FIFO waiting list (`train_id`, `passenger_name`, `age`, `gender`, `berth_pref`).
- `POST /api/cancel` — Cancels a ticket by `pnr`; if confirmed, immediately dequeues `WL-1` and promotes them into the exact freed seat.
- `GET /api/pnr?pnr=1001` — O(1) hash table PNR lookup.
- `POST /api/reset` — Resets simulation to initial demo data.

## Viva Defense Quick Notes
- **Why a Linked FIFO Queue for Waiting List?** Waiting list promotion must strictly follow First-Come, First-Served order. Maintaining `front` and `rear` pointers gives **O(1)** `enqueue` when a train fills up and **O(1)** `dequeue` when a confirmed seat opens, without shifting array elements.
- **How does auto-promotion work on cancellation?** `rail_cancel_ticket()` looks up the PNR in **O(1)** via the Hash Table, removes the passenger from the Confirmed Linked List, and immediately calls `waitlist_dequeue()`. If a passenger is waiting, they inherit the exact freed `seat_number` and `assigned_berth`, are appended to the Confirmed Linked List, and their Hash Table record updates in place.
- **Why a Hash Table alongside the Linked List and Queue?** A passenger checking PNR status or cancelling a ticket should not require scanning every train's confirmed list and waiting list. Hashing `pnr % 101` with separate chaining locates the `Ticket*` pointer in **O(1)** average time.
