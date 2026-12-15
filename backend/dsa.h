#ifndef RAILRESERVE_DSA_H
#define RAILRESERVE_DSA_H

#include <stdbool.h>
#include <stddef.h>

#define MAX_TRAINS 24
#define MAX_SEATS 12
#define MAX_NAME_LEN 64
#define MAX_TRAIN_NAME 64
#define MAX_ROUTE_LEN 64
#define MAX_LOG_MSG 160
#define MAX_LOGS 30
#define HASH_TABLE_SIZE 401

typedef enum {
    STATUS_CONFIRMED = 0,
    STATUS_WAITLISTED = 1,
    STATUS_CANCELLED = 2
} TicketStatus;

typedef enum {
    BERTH_ANY = 0,
    BERTH_LOWER = 1,
    BERTH_MIDDLE = 2,
    BERTH_UPPER = 3,
    BERTH_SIDE_LOWER = 4,
    BERTH_SIDE_UPPER = 5
} BerthType;

/* 1. Seat Array Element (O(1) direct index lookup) */
typedef struct {
    int seat_number;        /* 1-based seat number */
    BerthType berth;
    bool occupied;
    int pnr;                /* 0 if vacant */
} Seat;

/* Ticket Record (stored in Hash Table & referenced by Linked List / Queue) */
typedef struct Ticket {
    int pnr;
    int train_id;
    char passenger_name[MAX_NAME_LEN];
    int age;
    char gender[16];
    BerthType preferred_berth;
    BerthType assigned_berth;
    int seat_number;        /* >0 if CONFIRMED, 0 otherwise */
    int wl_position;        /* >0 if WAITLISTED, 0 otherwise */
    TicketStatus status;
    char booked_at[32];
} Ticket;

/* 2. Singly Linked List Node for Confirmed Bookings */
typedef struct ConfirmedNode {
    Ticket *ticket;
    struct ConfirmedNode *next;
} ConfirmedNode;

/* 3. Linked FIFO Queue Node for Waiting List */
typedef struct WaitlistNode {
    Ticket *ticket;
    struct WaitlistNode *next;
} WaitlistNode;

typedef struct {
    WaitlistNode *front;
    WaitlistNode *rear;
    int count;
} WaitlistQueue;

/* 4. Hash Table Bucket Node (Separate Chaining for O(1) PNR Lookup) */
typedef struct HashNode {
    int pnr;
    Ticket *ticket;
    struct HashNode *next;
} HashNode;

/* 5. LIFO Stack Node for Activity / Promotion Event Log */
typedef struct LogNode {
    int id;
    char operation[24];     /* BOOK, ENQUEUE, CANCEL, PROMOTE, RESET */
    char complexity[16];    /* O(1), O(n) */
    char message[MAX_LOG_MSG];
    char timestamp[32];
    struct LogNode *next;
} LogNode;

/* Train Structure combining Seat Array, Confirmed List, and Waiting List Queue */
typedef struct {
    int id;
    char number[16];
    char name[MAX_TRAIN_NAME];
    char route[MAX_ROUTE_LEN];
    char coach_code[16];
    int total_seats;
    int available_seats;
    Seat seats[MAX_SEATS];
    ConfirmedNode *confirmed_head;
    int confirmed_count;
    WaitlistQueue waitlist;
} Train;

/* Global System State */
typedef struct {
    Train trains[MAX_TRAINS];
    int train_count;
    HashNode *pnr_table[HASH_TABLE_SIZE];
    int next_pnr;
    LogNode *log_top;
    int log_count;
    int next_log_id;
    int total_bookings;
    int total_cancellations;
    int total_promotions;
} RailSystem;

/* Result returned by booking operation */
typedef struct {
    bool success;
    char error[128];
    Ticket *ticket;
} BookResult;

/* Result returned by cancellation operation */
typedef struct {
    bool success;
    char error[128];
    Ticket *cancelled_ticket;
    Ticket *promoted_ticket;   /* Non-NULL if a waitlisted passenger was promoted */
} CancelResult;

/* Core DSA Lifecycle & Operations */
void rail_init(RailSystem *sys);
void rail_free(RailSystem *sys);
void rail_reset(RailSystem *sys);

/* Booking, Cancellation & PNR Lookup */
BookResult rail_book_ticket(RailSystem *sys, int train_id, const char *name,
                            int age, const char *gender, BerthType pref);
CancelResult rail_cancel_ticket(RailSystem *sys, int pnr);
Ticket *rail_lookup_pnr(const RailSystem *sys, int pnr);

/* Helpers */
const char *berth_to_string(BerthType b);
const char *berth_to_short(BerthType b);
BerthType berth_from_string(const char *s);
const char *status_to_string(TicketStatus s);

/* JSON Serialization (writes into caller buffer, returns bytes written) */
size_t rail_state_to_json(const RailSystem *sys, char *buf, size_t cap);
size_t rail_ticket_to_json(const RailSystem *sys, const Ticket *t, char *buf, size_t cap);

#endif /* RAILRESERVE_DSA_H */