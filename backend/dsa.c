#include "dsa.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------------- Internal Utility Helpers ---------------- */

static void get_timestamp(char *buf, size_t cap) {
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (lt) {
        strftime(buf, cap, "%H:%M:%S", lt);
    } else {
        snprintf(buf, cap, "00:00:00");
    }
}

static void safe_copy(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    strncpy(dst, src, cap - 1);
    dst[cap - 1] = '\0';
}

static void json_escape(const char *src, char *dst, size_t cap) {
    size_t j = 0;
    if (!src || cap == 0) {
        if (dst && cap > 0) dst[0] = '\0';
        return;
    }
    for (size_t i = 0; src[i] != '\0' && j + 2 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '"' || c == '\\') {
            if (j + 2 >= cap) break;
            dst[j++] = '\\';
            dst[j++] = (char)c;
        } else if (c == '\n') {
            if (j + 2 >= cap) break;
            dst[j++] = '\\';
            dst[j++] = 'n';
        } else if (c == '\r') {
            if (j + 2 >= cap) break;
            dst[j++] = '\\';
            dst[j++] = 'r';
        } else if (c == '\t') {
            if (j + 2 >= cap) break;
            dst[j++] = '\\';
            dst[j++] = 't';
        } else if (c >= 32) {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

/* ---------------- Berth & Status Helpers ---------------- */

const char *berth_to_string(BerthType b) {
    switch (b) {
        case BERTH_LOWER:      return "Lower";
        case BERTH_MIDDLE:     return "Middle";
        case BERTH_UPPER:      return "Upper";
        case BERTH_SIDE_LOWER: return "Side Lower";
        case BERTH_SIDE_UPPER: return "Side Upper";
        default:               return "Any";
    }
}

const char *berth_to_short(BerthType b) {
    switch (b) {
        case BERTH_LOWER:      return "LB";
        case BERTH_MIDDLE:     return "MB";
        case BERTH_UPPER:      return "UB";
        case BERTH_SIDE_LOWER: return "SL";
        case BERTH_SIDE_UPPER: return "SU";
        default:               return "ANY";
    }
}

BerthType berth_from_string(const char *s) {
    if (!s) return BERTH_ANY;
    if (strcmp(s, "LB") == 0 || strcmp(s, "Lower") == 0 || strcmp(s, "LOWER") == 0) return BERTH_LOWER;
    if (strcmp(s, "MB") == 0 || strcmp(s, "Middle") == 0 || strcmp(s, "MIDDLE") == 0) return BERTH_MIDDLE;
    if (strcmp(s, "UB") == 0 || strcmp(s, "Upper") == 0 || strcmp(s, "UPPER") == 0) return BERTH_UPPER;
    if (strcmp(s, "SL") == 0 || strcmp(s, "Side Lower") == 0 || strcmp(s, "SIDE_LOWER") == 0) return BERTH_SIDE_LOWER;
    if (strcmp(s, "SU") == 0 || strcmp(s, "Side Upper") == 0 || strcmp(s, "SIDE_UPPER") == 0) return BERTH_SIDE_UPPER;
    return BERTH_ANY;
}

const char *status_to_string(TicketStatus s) {
    switch (s) {
        case STATUS_CONFIRMED:  return "CONFIRMED";
        case STATUS_WAITLISTED: return "WAITLISTED";
        case STATUS_CANCELLED:  return "CANCELLED";
        default:                return "UNKNOWN";
    }
}

/* ---------------- 1. Hash Table Operations (O(1) avg) ---------------- */

static unsigned int hash_pnr(int pnr) {
    if (pnr < 0) pnr = -pnr;
    return (unsigned int)(pnr % HASH_TABLE_SIZE);
}

static void hash_insert(RailSystem *sys, Ticket *t) {
    unsigned int idx = hash_pnr(t->pnr);
    HashNode *node = (HashNode *)malloc(sizeof(HashNode));
    if (!node) return;
    node->pnr = t->pnr;
    node->ticket = t;
    node->next = sys->pnr_table[idx];
    sys->pnr_table[idx] = node;
}

Ticket *rail_lookup_pnr(const RailSystem *sys, int pnr) {
    if (!sys || pnr <= 0) return NULL;
    unsigned int idx = hash_pnr(pnr);
    HashNode *curr = sys->pnr_table[idx];
    while (curr) {
        if (curr->pnr == pnr) return curr->ticket;
        curr = curr->next;
    }
    return NULL;
}

/* ---------------- 2. LIFO Activity Stack Operations (O(1) push) ---------------- */

static void push_log(RailSystem *sys, const char *op, const char *complexity, const char *msg) {
    LogNode *node = (LogNode *)malloc(sizeof(LogNode));
    if (!node) return;
    node->id = sys->next_log_id++;
    safe_copy(node->operation, sizeof(node->operation), op);
    safe_copy(node->complexity, sizeof(node->complexity), complexity);
    safe_copy(node->message, sizeof(node->message), msg);
    get_timestamp(node->timestamp, sizeof(node->timestamp));
    node->next = sys->log_top;
    sys->log_top = node;
    sys->log_count++;

    /* Trim oldest node if stack exceeds MAX_LOGS */
    if (sys->log_count > MAX_LOGS) {
        LogNode *curr = sys->log_top;
        int i = 1;
        while (curr && curr->next && i < MAX_LOGS) {
            curr = curr->next;
            i++;
        }
        if (curr && curr->next) {
            free(curr->next);
            curr->next = NULL;
            sys->log_count = MAX_LOGS;
        }
    }
}

/* ---------------- 3. Confirmed Singly Linked List Operations ---------------- */

static void confirmed_append(Train *tr, Ticket *t) {
    ConfirmedNode *node = (ConfirmedNode *)malloc(sizeof(ConfirmedNode));
    if (!node) return;
    node->ticket = t;
    node->next = NULL;

    if (!tr->confirmed_head) {
        tr->confirmed_head = node;
    } else {
        ConfirmedNode *curr = tr->confirmed_head;
        while (curr->next) curr = curr->next;
        curr->next = node;
    }
    tr->confirmed_count++;
}

static bool confirmed_remove(Train *tr, int pnr) {
    ConfirmedNode *curr = tr->confirmed_head;
    ConfirmedNode *prev = NULL;
    while (curr) {
        if (curr->ticket->pnr == pnr) {
            if (prev) prev->next = curr->next;
            else tr->confirmed_head = curr->next;
            free(curr);
            tr->confirmed_count--;
            return true;
        }
        prev = curr;
        curr = curr->next;
    }
    return false;
}

/* ---------------- 4. Waiting List FIFO Queue Operations ---------------- */

static void waitlist_refresh_positions(WaitlistQueue *q) {
    int pos = 1;
    WaitlistNode *curr = q->front;
    while (curr) {
        curr->ticket->wl_position = pos++;
        curr = curr->next;
    }
}

/* O(1) Enqueue at rear */
static void waitlist_enqueue(WaitlistQueue *q, Ticket *t) {
    WaitlistNode *node = (WaitlistNode *)malloc(sizeof(WaitlistNode));
    if (!node) return;
    node->ticket = t;
    node->next = NULL;

    if (!q->rear) {
        q->front = q->rear = node;
    } else {
        q->rear->next = node;
        q->rear = node;
    }
    q->count++;
    t->wl_position = q->count;
}

/* O(1) Dequeue from front */
static Ticket *waitlist_dequeue(WaitlistQueue *q) {
    if (!q->front) return NULL;
    WaitlistNode *node = q->front;
    Ticket *t = node->ticket;
    q->front = node->next;
    if (!q->front) q->rear = NULL;
    free(node);
    q->count--;
    t->wl_position = 0;
    waitlist_refresh_positions(q);
    return t;
}

/* O(n) Removal of specific PNR from waiting list */
static bool waitlist_remove_pnr(WaitlistQueue *q, int pnr) {
    WaitlistNode *curr = q->front;
    WaitlistNode *prev = NULL;
    while (curr) {
        if (curr->ticket->pnr == pnr) {
            if (prev) prev->next = curr->next;
            else q->front = curr->next;
            if (curr == q->rear) q->rear = prev;
            curr->ticket->wl_position = 0;
            free(curr);
            q->count--;
            waitlist_refresh_positions(q);
            return true;
        }
        prev = curr;
        curr = curr->next;
    }
    return false;
}

/* ---------------- Train Setup & Seat Allocation ---------------- */

static void init_train(Train *tr, int id, const char *number, const char *name,
                       const char *route, const char *coach_code, int total_seats) {
    static const BerthType layout_pattern[8] = {
        BERTH_LOWER, BERTH_MIDDLE, BERTH_UPPER,
        BERTH_LOWER, BERTH_MIDDLE, BERTH_UPPER,
        BERTH_SIDE_LOWER, BERTH_SIDE_UPPER
    };

    memset(tr, 0, sizeof(Train));
    tr->id = id;
    safe_copy(tr->number, sizeof(tr->number), number);
    safe_copy(tr->name, sizeof(tr->name), name);
    safe_copy(tr->route, sizeof(tr->route), route);
    safe_copy(tr->coach_code, sizeof(tr->coach_code), coach_code);
    if (total_seats > MAX_SEATS) total_seats = MAX_SEATS;
    tr->total_seats = total_seats;
    tr->available_seats = total_seats;

    for (int i = 0; i < total_seats; i++) {
        tr->seats[i].seat_number = i + 1;
        tr->seats[i].berth = layout_pattern[i % 8];
        tr->seats[i].occupied = false;
        tr->seats[i].pnr = 0;
    }
}

static Train *find_train(RailSystem *sys, int train_id) {
    for (int i = 0; i < sys->train_count; i++) {
        if (sys->trains[i].id == train_id) return &sys->trains[i];
    }
    return NULL;
}

static const Train *find_train_const(const RailSystem *sys, int train_id) {
    for (int i = 0; i < sys->train_count; i++) {
        if (sys->trains[i].id == train_id) return &sys->trains[i];
    }
    return NULL;
}

static int find_free_seat_index(const Train *tr, BerthType pref) {
    if (pref != BERTH_ANY) {
        for (int i = 0; i < tr->total_seats; i++) {
            if (!tr->seats[i].occupied && tr->seats[i].berth == pref) {
                return i;
            }
        }
    }
    for (int i = 0; i < tr->total_seats; i++) {
        if (!tr->seats[i].occupied) {
            return i;
        }
    }
    return -1;
}

/* ---------------- Public Lifecycle API ---------------- */

static void seed_demo_data(RailSystem *sys) {
    /* Train 1 (6 seats): 6 confirmed + 3 waiting list */
    rail_book_ticket(sys, 1, "Aarav Sen", 28, "M", BERTH_LOWER);
    rail_book_ticket(sys, 1, "Meera Das", 34, "F", BERTH_SIDE_LOWER);
    rail_book_ticket(sys, 1, "Rohan Roy", 22, "M", BERTH_UPPER);
    rail_book_ticket(sys, 1, "Ananya Bose", 45, "F", BERTH_LOWER);
    rail_book_ticket(sys, 1, "Vikram Dutta", 31, "M", BERTH_MIDDLE);
    rail_book_ticket(sys, 1, "Sayan Banerjee", 25, "M", BERTH_UPPER);
    rail_book_ticket(sys, 1, "Neha Kulkarni", 29, "F", BERTH_LOWER);
    rail_book_ticket(sys, 1, "Arnab Chatterjee", 33, "M", BERTH_ANY);
    rail_book_ticket(sys, 1, "Puja Sarkar", 24, "F", BERTH_SIDE_LOWER);

    /* Train 2 (6 seats): 6 confirmed + 3 waiting list */
    rail_book_ticket(sys, 2, "Soumya Ghosh", 26, "M", BERTH_LOWER);
    rail_book_ticket(sys, 2, "Priya Mukherjee", 29, "F", BERTH_UPPER);
    rail_book_ticket(sys, 2, "Kunal Mitra", 40, "M", BERTH_SIDE_LOWER);
    rail_book_ticket(sys, 2, "Riya Chatterjee", 24, "F", BERTH_MIDDLE);
    rail_book_ticket(sys, 2, "Arjun Nair", 37, "M", BERTH_LOWER);
    rail_book_ticket(sys, 2, "Sneha Paul", 21, "F", BERTH_UPPER);
    rail_book_ticket(sys, 2, "Debjit Saha", 30, "M", BERTH_ANY);
    rail_book_ticket(sys, 2, "Tanya Verma", 27, "F", BERTH_LOWER);
    rail_book_ticket(sys, 2, "Subham Dey", 23, "M", BERTH_MIDDLE);

    /* Train 4 (6 seats): 6 confirmed + 2 waiting list */
    rail_book_ticket(sys, 4, "Indranil Roy", 42, "M", BERTH_LOWER);
    rail_book_ticket(sys, 4, "Shreya Sen", 28, "F", BERTH_MIDDLE);
    rail_book_ticket(sys, 4, "Ritwik Pal", 31, "M", BERTH_UPPER);
    rail_book_ticket(sys, 4, "Aditi Nandi", 26, "F", BERTH_LOWER);
    rail_book_ticket(sys, 4, "Gourav Halder", 35, "M", BERTH_MIDDLE);
    rail_book_ticket(sys, 4, "Moumita Kar", 39, "F", BERTH_UPPER);
    rail_book_ticket(sys, 4, "Tanmoy Mondal", 27, "M", BERTH_ANY);
    rail_book_ticket(sys, 4, "Sohini Kundu", 22, "F", BERTH_LOWER);

    /* Train 5 (6 seats): 6 confirmed + 2 waiting list */
    rail_book_ticket(sys, 5, "Abhishek Biswas", 29, "M", BERTH_LOWER);
    rail_book_ticket(sys, 5, "Disha Chakraborty", 25, "F", BERTH_UPPER);
    rail_book_ticket(sys, 5, "Pratik Shaw", 34, "M", BERTH_MIDDLE);
    rail_book_ticket(sys, 5, "Swati Roy", 41, "F", BERTH_LOWER);
    rail_book_ticket(sys, 5, "Nikhil Gupta", 27, "M", BERTH_UPPER);
    rail_book_ticket(sys, 5, "Ankita Majumdar", 23, "F", BERTH_MIDDLE);
    rail_book_ticket(sys, 5, "Sudipto Bose", 36, "M", BERTH_ANY);
    rail_book_ticket(sys, 5, "Rupsa Das", 24, "F", BERTH_LOWER);

    /* Train 8 (6 seats): 6 confirmed + 2 waiting list */
    rail_book_ticket(sys, 8, "Karthik Iyer", 32, "M", BERTH_LOWER);
    rail_book_ticket(sys, 8, "Divya Menon", 28, "F", BERTH_UPPER);
    rail_book_ticket(sys, 8, "Suresh Reddy", 44, "M", BERTH_MIDDLE);
    rail_book_ticket(sys, 8, "Lakshmi Nair", 38, "F", BERTH_LOWER);
    rail_book_ticket(sys, 8, "Varun Krishnan", 26, "M", BERTH_UPPER);
    rail_book_ticket(sys, 8, "Kavya Rao", 22, "F", BERTH_MIDDLE);
    rail_book_ticket(sys, 8, "Pranav Joshi", 30, "M", BERTH_ANY);
    rail_book_ticket(sys, 8, "Meghna Pillai", 27, "F", BERTH_LOWER);
}

void rail_init(RailSystem *sys) {
    memset(sys, 0, sizeof(RailSystem));
    sys->train_count = 23;
    sys->next_pnr = 1001;
    sys->next_log_id = 1;

    /* Original 3 trains */
    init_train(&sys->trains[0],  1,  "12301", "Howrah Rajdhani Express",     "Howrah (HWH) -> New Delhi (NDLS)",          "B1 (3A)", 6);
    init_train(&sys->trains[1],  2,  "12019", "Howrah Shatabdi Express",     "Howrah (HWH) -> Ranchi (RNC)",              "C1 (CC)", 6);
    init_train(&sys->trains[2],  3,  "12377", "Padatik Express",             "Sealdah (SDAH) -> New Alipurduar (NOQ)",    "S1 (SL)", 8);

    /* 20 additional trains */
    init_train(&sys->trains[3],  4,  "12313", "Sealdah Rajdhani Express",    "Sealdah (SDAH) -> New Delhi (NDLS)",        "A1 (2A)", 6);
    init_train(&sys->trains[4],  5,  "22301", "Howrah NJP Vande Bharat",     "Howrah (HWH) -> New Jalpaiguri (NJP)",      "C2 (CC)", 6);
    init_train(&sys->trains[5],  6,  "12259", "Sealdah Duronto Express",     "Sealdah (SDAH) -> Bikaner (BKN)",           "B2 (3A)", 6);
    init_train(&sys->trains[6],  7,  "12343", "Darjeeling Mail",             "Sealdah (SDAH) -> Haldibari (HDB)",         "B1 (3A)", 6);
    init_train(&sys->trains[7],  8,  "12841", "Coromandel Express",          "Shalimar (SHM) -> Chennai Central (MAS)",   "S2 (SL)", 6);
    init_train(&sys->trains[8],  9,  "12860", "Gitanjali Express",           "Howrah (HWH) -> Mumbai CSMT (CSMT)",        "B3 (3A)", 6);
    init_train(&sys->trains[9],  10, "12839", "Howrah Chennai Mail",         "Howrah (HWH) -> Chennai Central (MAS)",     "S3 (SL)", 6);
    init_train(&sys->trains[10], 11, "12321", "Howrah Mumbai Mail",          "Howrah (HWH) -> Mumbai CSMT (CSMT)",        "B1 (3A)", 6);
    init_train(&sys->trains[11], 12, "12834", "Howrah Ahmedabad SF Exp",     "Howrah (HWH) -> Ahmedabad (ADI)",           "S1 (SL)", 6);
    init_train(&sys->trains[12], 13, "12245", "Howrah SMVT Duronto Exp",     "Howrah (HWH) -> SMVT Bengaluru (SMVB)",     "B4 (3A)", 6);
    init_train(&sys->trains[13], 14, "12311", "Netaji Express",              "Howrah (HWH) -> Kalka (KLK)",               "S4 (SL)", 6);
    init_train(&sys->trains[14], 15, "12801", "Purushottam Express",         "Puri (PURI) -> New Delhi (NDLS)",           "B2 (3A)", 6);
    init_train(&sys->trains[15], 16, "12837", "Howrah Puri SF Express",      "Howrah (HWH) -> Puri (PURI)",               "S5 (SL)", 6);
    init_train(&sys->trains[16], 17, "12345", "Saraighat Express",           "Howrah (HWH) -> Guwahati (GHY)",            "B1 (3A)", 6);
    init_train(&sys->trains[17], 18, "12381", "Poorva Express",              "Howrah (HWH) -> New Delhi (NDLS)",          "A2 (2A)", 6);
    init_train(&sys->trains[18], 19, "13147", "Uttar Banga Express",         "Sealdah (SDAH) -> Bamanhat (BXT)",          "S2 (SL)", 6);
    init_train(&sys->trains[19], 20, "12951", "Mumbai Tejas Rajdhani",       "Mumbai Central (MMCT) -> New Delhi (NDLS)", "A1 (2A)", 6);
    init_train(&sys->trains[20], 21, "12305", "Howrah Rajdhani (Patna)",     "Howrah (HWH) -> New Delhi via Patna",       "B2 (3A)", 6);
    init_train(&sys->trains[21], 22, "22823", "Bhubaneswar Rajdhani",        "Bhubaneswar (BBS) -> New Delhi (NDLS)",     "A1 (2A)", 6);
    init_train(&sys->trains[22], 23, "12307", "Howrah Jodhpur Express",      "Howrah (HWH) -> Jodhpur (JU)",              "S1 (SL)", 6);

    seed_demo_data(sys);
}

void rail_free(RailSystem *sys) {
    if (!sys) return;

    /* Free confirmed linked lists and waiting list queues */
    for (int i = 0; i < sys->train_count; i++) {
        ConfirmedNode *c = sys->trains[i].confirmed_head;
        while (c) {
            ConfirmedNode *next = c->next;
            free(c);
            c = next;
        }
        sys->trains[i].confirmed_head = NULL;

        WaitlistNode *w = sys->trains[i].waitlist.front;
        while (w) {
            WaitlistNode *next = w->next;
            free(w);
            w = next;
        }
        sys->trains[i].waitlist.front = NULL;
        sys->trains[i].waitlist.rear = NULL;
    }

    /* Free all Ticket structs via Hash Table */
    for (int i = 0; i < HASH_TABLE_SIZE; i++) {
        HashNode *h = sys->pnr_table[i];
        while (h) {
            HashNode *next = h->next;
            free(h->ticket);
            free(h);
            h = next;
        }
        sys->pnr_table[i] = NULL;
    }

    /* Free LIFO activity log stack */
    LogNode *l = sys->log_top;
    while (l) {
        LogNode *next = l->next;
        free(l);
        l = next;
    }
    sys->log_top = NULL;
}

void rail_reset(RailSystem *sys) {
    rail_free(sys);
    rail_init(sys);
    push_log(sys, "RESET", "O(n)", "System reset to initial demo state.");
}

/* ---------------- Core Operations: Book & Cancel ---------------- */

BookResult rail_book_ticket(RailSystem *sys, int train_id, const char *name,
                            int age, const char *gender, BerthType pref) {
    BookResult res;
    memset(&res, 0, sizeof(res));

    Train *tr = find_train(sys, train_id);
    if (!tr) {
        safe_copy(res.error, sizeof(res.error), "Invalid train ID.");
        return res;
    }
    if (!name || strlen(name) == 0) {
        safe_copy(res.error, sizeof(res.error), "Passenger name is required.");
        return res;
    }
    if (age < 1 || age > 120) {
        safe_copy(res.error, sizeof(res.error), "Age must be between 1 and 120.");
        return res;
    }

    Ticket *t = (Ticket *)calloc(1, sizeof(Ticket));
    if (!t) {
        safe_copy(res.error, sizeof(res.error), "Out of memory.");
        return res;
    }

    t->pnr = sys->next_pnr++;
    t->train_id = train_id;
    safe_copy(t->passenger_name, sizeof(t->passenger_name), name);
    t->age = age;
    safe_copy(t->gender, sizeof(t->gender), (gender && gender[0]) ? gender : "Other");
    t->preferred_berth = pref;
    get_timestamp(t->booked_at, sizeof(t->booked_at));

    int seat_idx = find_free_seat_index(tr, pref);
    char log_msg[MAX_LOG_MSG];

    if (seat_idx >= 0) {
        /* Allocate Seat in O(1) array slot & append to Confirmed Linked List */
        tr->seats[seat_idx].occupied = true;
        tr->seats[seat_idx].pnr = t->pnr;
        tr->available_seats--;

        t->status = STATUS_CONFIRMED;
        t->seat_number = tr->seats[seat_idx].seat_number;
        t->assigned_berth = tr->seats[seat_idx].berth;
        t->wl_position = 0;

        confirmed_append(tr, t);
        hash_insert(sys, t);
        sys->total_bookings++;

        snprintf(log_msg, sizeof(log_msg),
                 "PNR %d (%s) confirmed on %s Seat #%d (%s)",
                 t->pnr, t->passenger_name, tr->number,
                 t->seat_number, berth_to_short(t->assigned_berth));
        push_log(sys, "BOOK", "O(1)", log_msg);
    } else {
        /* Coach is full -> Enqueue into FIFO Waiting List Queue in O(1) */
        t->status = STATUS_WAITLISTED;
        t->seat_number = 0;
        t->assigned_berth = BERTH_ANY;

        waitlist_enqueue(&tr->waitlist, t);
        hash_insert(sys, t);
        sys->total_bookings++;

        snprintf(log_msg, sizeof(log_msg),
                 "Coach full on %s -> PNR %d (%s) enqueued at WL-%d",
                 tr->number, t->pnr, t->passenger_name, t->wl_position);
        push_log(sys, "ENQUEUE", "O(1)", log_msg);
    }

    res.success = true;
    res.ticket = t;
    return res;
}

CancelResult rail_cancel_ticket(RailSystem *sys, int pnr) {
    CancelResult res;
    memset(&res, 0, sizeof(res));

    Ticket *t = rail_lookup_pnr(sys, pnr);
    if (!t) {
        safe_copy(res.error, sizeof(res.error), "PNR not found in hash table.");
        return res;
    }
    if (t->status == STATUS_CANCELLED) {
        safe_copy(res.error, sizeof(res.error), "Ticket is already cancelled.");
        return res;
    }

    Train *tr = find_train(sys, t->train_id);
    if (!tr) {
        safe_copy(res.error, sizeof(res.error), "Associated train not found.");
        return res;
    }

    char log_msg[MAX_LOG_MSG];

    if (t->status == STATUS_CONFIRMED) {
        int freed_seat_num = t->seat_number;
        int seat_idx = freed_seat_num - 1;

        /* Remove from Confirmed Singly Linked List */
        confirmed_remove(tr, pnr);

        /* Mark ticket cancelled */
        t->status = STATUS_CANCELLED;
        t->seat_number = 0;
        t->wl_position = 0;
        sys->total_cancellations++;

        snprintf(log_msg, sizeof(log_msg),
                 "PNR %d (%s) cancelled on %s -> Seat #%d freed",
                 t->pnr, t->passenger_name, tr->number, freed_seat_num);
        push_log(sys, "CANCEL", "O(n)", log_msg);

        /* Check FIFO Waiting List Queue -> Auto-promote front passenger in O(1)! */
        Ticket *promoted = waitlist_dequeue(&tr->waitlist);
        if (promoted) {
            tr->seats[seat_idx].occupied = true;
            tr->seats[seat_idx].pnr = promoted->pnr;

            promoted->status = STATUS_CONFIRMED;
            promoted->seat_number = tr->seats[seat_idx].seat_number;
            promoted->assigned_berth = tr->seats[seat_idx].berth;
            promoted->wl_position = 0;

            confirmed_append(tr, promoted);
            sys->total_promotions++;

            snprintf(log_msg, sizeof(log_msg),
                     "FIFO Dequeue: PNR %d (%s) promoted from WL-1 -> Seat #%d (%s)",
                     promoted->pnr, promoted->passenger_name,
                     promoted->seat_number, berth_to_short(promoted->assigned_berth));
            push_log(sys, "PROMOTE", "O(1)", log_msg);

            res.promoted_ticket = promoted;
        } else {
            tr->seats[seat_idx].occupied = false;
            tr->seats[seat_idx].pnr = 0;
            tr->available_seats++;
        }
    } else if (t->status == STATUS_WAITLISTED) {
        int old_wl = t->wl_position;
        waitlist_remove_pnr(&tr->waitlist, pnr);
        t->status = STATUS_CANCELLED;
        sys->total_cancellations++;

        snprintf(log_msg, sizeof(log_msg),
                 "PNR %d (%s) removed from WL-%d on %s (queue shifted)",
                 t->pnr, t->passenger_name, old_wl, tr->number);
        push_log(sys, "CANCEL", "O(n)", log_msg);
    }

    res.success = true;
    res.cancelled_ticket = t;
    return res;
}

/* ---------------- JSON Serialization ---------------- */

static void append_fmt(char *buf, size_t cap, size_t *pos, const char *fmt, ...) {
    if (*pos >= cap) return;
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf + *pos, cap - *pos, fmt, args);
    va_end(args);
    if (n > 0) {
        size_t un = (size_t)n;
        if (*pos + un >= cap) *pos = cap - 1;
        else *pos += un;
    }
}


size_t rail_ticket_to_json(const RailSystem *sys, const Ticket *t, char *buf, size_t cap) {
    size_t pos = 0;
    if (!t) {
        append_fmt(buf, cap, &pos, "null");
        return pos;
    }
    char esc_name[MAX_NAME_LEN * 2];
    char esc_gender[32];
    char esc_tname[MAX_TRAIN_NAME * 2];
    json_escape(t->passenger_name, esc_name, sizeof(esc_name));
    json_escape(t->gender, esc_gender, sizeof(esc_gender));

    const Train *tr = find_train_const(sys, t->train_id);
    json_escape(tr ? tr->name : "", esc_tname, sizeof(esc_tname));

    append_fmt(buf, cap, &pos,
               "{\"pnr\":%d,\"train_id\":%d,\"train_number\":\"%s\",\"train_name\":\"%s\","
               "\"coach\":\"%s\",\"passenger_name\":\"%s\",\"age\":%d,\"gender\":\"%s\","
               "\"preferred_berth\":\"%s\",\"assigned_berth\":\"%s\",\"assigned_berth_short\":\"%s\","
               "\"seat_number\":%d,\"wl_position\":%d,\"status\":\"%s\",\"booked_at\":\"%s\"}",
               t->pnr, t->train_id, tr ? tr->number : "", esc_tname,
               tr ? tr->coach_code : "", esc_name, t->age, esc_gender,
               berth_to_string(t->preferred_berth),
               berth_to_string(t->assigned_berth),
               berth_to_short(t->assigned_berth),
               t->seat_number, t->wl_position,
               status_to_string(t->status), t->booked_at);
    return pos;
}

size_t rail_state_to_json(const RailSystem *sys, char *buf, size_t cap) {
    size_t pos = 0;
    append_fmt(buf, cap, &pos,
               "{\"stats\":{\"total_bookings\":%d,\"total_cancellations\":%d,"
               "\"total_promotions\":%d,\"hash_buckets\":%d},\"trains\":[",
               sys->total_bookings, sys->total_cancellations,
               sys->total_promotions, HASH_TABLE_SIZE);

    for (int i = 0; i < sys->train_count; i++) {
        const Train *tr = &sys->trains[i];
        char esc_name[MAX_TRAIN_NAME * 2];
        char esc_route[MAX_ROUTE_LEN * 2];
        json_escape(tr->name, esc_name, sizeof(esc_name));
        json_escape(tr->route, esc_route, sizeof(esc_route));

        if (i > 0) append_fmt(buf, cap, &pos, ",");
        append_fmt(buf, cap, &pos,
                   "{\"id\":%d,\"number\":\"%s\",\"name\":\"%s\",\"route\":\"%s\","
                   "\"coach_code\":\"%s\",\"total_seats\":%d,\"available_seats\":%d,"
                   "\"confirmed_count\":%d,\"waitlist_count\":%d,\"seats\":[",
                   tr->id, tr->number, esc_name, esc_route, tr->coach_code,
                   tr->total_seats, tr->available_seats,
                   tr->confirmed_count, tr->waitlist.count);

        for (int s = 0; s < tr->total_seats; s++) {
            const Seat *st = &tr->seats[s];
            const Ticket *occ = st->occupied ? rail_lookup_pnr(sys, st->pnr) : NULL;
            char esc_p[MAX_NAME_LEN * 2] = "";
            if (occ) json_escape(occ->passenger_name, esc_p, sizeof(esc_p));
            if (s > 0) append_fmt(buf, cap, &pos, ",");
            append_fmt(buf, cap, &pos,
                       "{\"seat_number\":%d,\"berth\":\"%s\",\"berth_short\":\"%s\","
                       "\"occupied\":%s,\"pnr\":%d,\"passenger_name\":\"%s\"}",
                       st->seat_number, berth_to_string(st->berth),
                       berth_to_short(st->berth),
                       st->occupied ? "true" : "false",
                       st->pnr, esc_p);
        }

        append_fmt(buf, cap, &pos, "],\"confirmed\":[");
        ConfirmedNode *cn = tr->confirmed_head;
        bool first = true;
        while (cn) {
            if (!first) append_fmt(buf, cap, &pos, ",");
            first = false;
            pos += rail_ticket_to_json(sys, cn->ticket, buf + pos, cap - pos);
            cn = cn->next;
        }

        append_fmt(buf, cap, &pos, "],\"waitlist\":[");
        WaitlistNode *wn = tr->waitlist.front;
        first = true;
        while (wn) {
            if (!first) append_fmt(buf, cap, &pos, ",");
            first = false;
            pos += rail_ticket_to_json(sys, wn->ticket, buf + pos, cap - pos);
            wn = wn->next;
        }
        append_fmt(buf, cap, &pos, "]}");
    }

    append_fmt(buf, cap, &pos, "],\"logs\":[");
    LogNode *ln = sys->log_top;
    bool first_log = true;
    while (ln) {
        char esc_msg[MAX_LOG_MSG * 2];
        json_escape(ln->message, esc_msg, sizeof(esc_msg));
        if (!first_log) append_fmt(buf, cap, &pos, ",");
        first_log = false;
        append_fmt(buf, cap, &pos,
                   "{\"id\":%d,\"operation\":\"%s\",\"complexity\":\"%s\","
                   "\"message\":\"%s\",\"timestamp\":\"%s\"}",
                   ln->id, ln->operation, ln->complexity, esc_msg, ln->timestamp);
        ln = ln->next;
    }

    append_fmt(buf, cap, &pos, "]}");
    return pos;
}