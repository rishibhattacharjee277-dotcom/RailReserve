#include "dsa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void flush_stdin(void) {
    int c;
    while ((c = getchar()) != '\n' && c != EOF) {}
}

static void print_train_status(const RailSystem *sys, int train_id) {
    for (int i = 0; i < sys->train_count; i++) {
        const Train *tr = &sys->trains[i];
        if (tr->id != train_id) continue;

        printf("\n=== %s %s (%s) ===\n", tr->number, tr->name, tr->coach_code);
        printf("Route: %s | Available: %d/%d | Waitlist: %d\n",
               tr->route, tr->available_seats, tr->total_seats, tr->waitlist.count);

        printf("\n[Seat Array - O(1) Direct Index]\n");
        for (int s = 0; s < tr->total_seats; s++) {
            const Seat *st = &tr->seats[s];
            if (st->occupied) {
                Ticket *t = rail_lookup_pnr(sys, st->pnr);
                printf("  Seat #%d (%s): BOOKED -> PNR %d (%s)\n",
                       st->seat_number, berth_to_short(st->berth),
                       st->pnr, t ? t->passenger_name : "Unknown");
            } else {
                printf("  Seat #%d (%s): AVAILABLE\n",
                       st->seat_number, berth_to_short(st->berth));
            }
        }

        printf("\n[Waiting List FIFO Queue (FRONT -> REAR)]\n");
        if (!tr->waitlist.front) {
            printf("  (Empty)\n");
        } else {
            WaitlistNode *w = tr->waitlist.front;
            while (w) {
                printf("  WL-%d -> PNR %d | %s (%d, %s)\n",
                       w->ticket->wl_position, w->ticket->pnr,
                       w->ticket->passenger_name, w->ticket->age, w->ticket->gender);
                w = w->next;
            }
        }
    }
}

int main(void) {
    RailSystem sys;
    rail_init(&sys);

    int choice = 0;
    while (1) {
        printf("\n--------------------------------------------------\n");
        printf("  RailReserve - Train Ticket & Waitlist DSA CLI\n");
        printf("--------------------------------------------------\n");
        printf("1. View Trains, Seat Array & Waiting List Queue\n");
        printf("2. Book Ticket (Seat Allocation / FIFO Enqueue)\n");
        printf("3. Cancel Ticket (Auto-Promote WL-1)\n");
        printf("4. Check PNR Status (O(1) Hash Lookup)\n");
        printf("5. View Activity Log Stack (LIFO)\n");
        printf("6. Reset Simulation\n");
        printf("0. Exit\n");
        printf("Enter choice: ");

        if (scanf("%d", &choice) != 1) {
            flush_stdin();
            continue;
        }
        flush_stdin();

        if (choice == 0) break;

        if (choice == 1) {
            int tid = 1;
            printf("Select Train (1=Rajdhani, 2=Shatabdi, 3=Padatik): ");
            if (scanf("%d", &tid) == 1) print_train_status(&sys, tid);
            flush_stdin();
        } else if (choice == 2) {
            int tid = 1, age = 25;
            char name[MAX_NAME_LEN], gender[16], berth[16];
            printf("Train ID (1-3): ");
            scanf("%d", &tid);
            flush_stdin();
            printf("Passenger Name: ");
            if (fgets(name, sizeof(name), stdin)) {
                name[strcspn(name, "\r\n")] = '\0';
            }
            printf("Age: ");
            scanf("%d", &age);
            flush_stdin();
            printf("Gender (M/F/Other): ");
            scanf("%15s", gender);
            printf("Berth Pref (ANY/LB/MB/UB/SL/SU): ");
            scanf("%15s", berth);
            flush_stdin();

            BookResult r = rail_book_ticket(&sys, tid, name, age, gender, berth_from_string(berth));
            if (r.success) {
                if (r.ticket->status == STATUS_CONFIRMED) {
                    printf("CONFIRMED! PNR: %d | Seat #%d (%s)\n",
                           r.ticket->pnr, r.ticket->seat_number,
                           berth_to_string(r.ticket->assigned_berth));
                } else {
                    printf("WAITLISTED! PNR: %d | Position: WL-%d\n",
                           r.ticket->pnr, r.ticket->wl_position);
                }
            } else {
                printf("Error: %s\n", r.error);
            }
        } else if (choice == 3) {
            int pnr = 0;
            printf("Enter PNR to cancel: ");
            scanf("%d", &pnr);
            flush_stdin();

            CancelResult r = rail_cancel_ticket(&sys, pnr);
            if (r.success) {
                printf("Cancelled PNR %d (%s).\n",
                       r.cancelled_ticket->pnr, r.cancelled_ticket->passenger_name);
                if (r.promoted_ticket) {
                    printf("AUTO-PROMOTED! PNR %d (%s) moved from WL-1 -> Seat #%d (%s)\n",
                           r.promoted_ticket->pnr, r.promoted_ticket->passenger_name,
                           r.promoted_ticket->seat_number,
                           berth_to_string(r.promoted_ticket->assigned_berth));
                }
            } else {
                printf("Error: %s\n", r.error);
            }
        } else if (choice == 4) {
            int pnr = 0;
            printf("Enter PNR: ");
            scanf("%d", &pnr);
            flush_stdin();
            Ticket *t = rail_lookup_pnr(&sys, pnr);
            if (!t) {
                printf("PNR %d not found.\n", pnr);
            } else {
                printf("PNR %d | %s (%d, %s) | Status: %s",
                       t->pnr, t->passenger_name, t->age, t->gender,
                       status_to_string(t->status));
                if (t->status == STATUS_CONFIRMED) {
                    printf(" | Seat #%d (%s)\n", t->seat_number, berth_to_string(t->assigned_berth));
                } else if (t->status == STATUS_WAITLISTED) {
                    printf(" | Position: WL-%d\n", t->wl_position);
                } else {
                    printf("\n");
                }
            }
        } else if (choice == 5) {
            printf("\n[LIFO Activity Stack - Most Recent First]\n");
            LogNode *l = sys.log_top;
            while (l) {
                printf("  [%s] %-7s (%s) %s\n", l->timestamp, l->operation, l->complexity, l->message);
                l = l->next;
            }
        } else if (choice == 6) {
            rail_reset(&sys);
            printf("Simulation reset.\n");
        }
    }

    rail_free(&sys);
    return 0;
}
