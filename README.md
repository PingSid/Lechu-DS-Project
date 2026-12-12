# Canteen Order Management System (C11)

A modular, dependency-free canteen console application built with standard C11.
It demonstrates a sorted singly linked menu, a staff-first priority queue with
strict FIFO inside each priority group, live sales reporting, and a deterministic
sample-day wait-time simulation.

## Build and run

```sh
make            # builds canteen (canteen.exe on Windows)
make run        # builds and starts the program
make clean
```

On Windows with MinGW:

```bat
mingw32-make
mingw32-make run
```

If MinGW is installed but `gcc` is not on `PATH`, add it for the current shell
first (adjust the path if yours differs):

```bat
set PATH=C:\MinGW\bin;%PATH%
mingw32-make
```

The Makefile compiles with:

```text
gcc -std=c11 -Wall -Wextra -Werror -pedantic -O2
```

The program has no third-party dependencies. ANSI colours are enabled on a
Windows console when virtual-terminal processing is available. Set `NO_COLOR=1`
to disable colours (useful when redirecting output).

## Project layout

| File | Responsibility |
|---|---|
| `menu.h` / `menu.c` | Sorted singly linked menu catalogue and sales counters |
| `order_queue.h` / `order_queue.c` | Order model, priority queue, kitchen timeline helpers |
| `report.h` / `report.c` | Daily sales ledger and isolated sample-day simulation |
| `main.c` | All terminal input/output, menus, tables, and feature orchestration |
| `Makefile` | Build, run, and clean targets |

Core data structures do not print anything; all UI code is kept in `main.c`.

## Features

1. **Menu management** – add, update, delete, search by ID, display, and seed
   with eight demo dishes. IDs stay sorted and duplicate IDs are rejected.
2. **Priority orders** – staff orders (`is_staff = 1`) always precede student
   orders (`is_staff = 0`); within a group, the auto-incrementing `order_id`
   guarantees strict FIFO. Each order snapshots dish names, prices, and prep
   times so later menu edits cannot change an accepted bill.
3. **Kitchen processing** – the next order is popped from the head, its queue
   wait is computed against the kitchen-free minute, and the completed sale is
   added to the daily ledger and the menu's `total_sold` counters.
4. **Daily report** – completed orders, revenue, item-wise units/revenue,
   average order value, average queue wait, and the most popular item.
5. **Sample-day simulation** – fifteen chronological arrivals (five staff and
   ten students) including a lunch rush. Orders are released by arrival minute
   and scheduled by priority, producing an exact wait for every row. Peak wait,
   service order, kitchen closing time, and simulated revenue are printed. The
   live queue, menu counters, and daily report are not modified.

## Complexity cheat sheet

Menu (`n` items, sorted singly linked list):

| Operation | Time |
|---|---|
| Add / update / delete / search | O(n) |
| Display / destroy | O(n) |

Queue (`n` pending orders, sorted singly linked list):

| Operation | Time | Why |
|---|---|---|
| Enqueue | O(n) | Find the first lower-priority node (append after peers) |
| Dequeue / peek | O(1) | Head node is always next |
| Display / destroy | O(n) | Visit every node once |

A binary max-heap would make enqueue O(log n), but requires a FIFO tie-break and
more code; the sorted list keeps "serve next" O(1) and is easier to defend.

## Demo flow for a viva

1. Run the program: the seeded menu is shown immediately.
2. Place a student order, then a staff order; open **View pending queue** and
   point out that the staff order sits above the earlier student order.
3. Process the next order: the receipt shows arrival, kitchen start, wait, prep,
   ready minute, and total.
4. Run **Daily sales report** to show item-wise units, revenue, average wait, and
   the most popular item.
5. Run **Simulate sample day & peak waiting time** and point out that a staff
   arrival can jump ahead while same-priority orders keep their original order.
6. Exit: pending orders and every menu/order node are freed.

## Input safety and ownership

- `fgets` input is line-cleared after overlong input; invalid numbers are
  rejected with a range message and never leave unread text in the stream.
- EOF or `0` at the main menu exits cleanly and frees pending orders.
- Menu nodes are owned by `Menu`; orders are owned by the queue until popped.
- `order_queue_destroy` frees pending orders; completed orders are freed right
  after reporting, so no allocation outlives its owner.
