#ifndef ORDER_QUEUE_H
#define ORDER_QUEUE_H

/*
 * order_queue.h - Priority queue for canteen orders.
 *
 * IMPLEMENTATION CHOICE: sorted singly linked list.
 * Nodes are kept in service order:
 *     staff first (is_staff == 1), then students (is_staff == 0),
 *     and ascending order_id within each group.
 *
 * The queue assigns every order a strictly increasing order_id when it is
 * enqueued. Appending a newcomer AFTER every existing node of its own
 * priority therefore guarantees strict FIFO within that priority.
 *
 * Complexity (n = pending orders):
 *   enqueue (order_queue_push) ... O(n) - find the insertion point
 *   dequeue (order_queue_pop)  ... O(1) - the head is always next
 *   peek / count ............... O(1)
 *   destroy .................... O(n)
 *
 * A binary max-heap would improve enqueue to O(log n), but it needs a
 * separate FIFO tie-break field, extra sift-up/down code, and O(log n)
 * dequeue. For a canteen queue this sorted list is smaller, easier to
 * explain in a viva, and gives the fastest possible "serve next" path.
 */

#include "menu.h"

#define ORDER_ID_START 1001
#define CUSTOMER_NAME_LEN 40
#define ORDER_MAX_LINES 12
#define ORDER_ITEM_QTY_LIMIT 99

/* A snapshot of one menu item taken when the order is placed, so later
 * menu edits cannot silently change an accepted order's bill. */
typedef struct {
    int item_id;
    char name[MENU_NAME_LEN];
    int quantity;
    double unit_price;
    int prep_time_mins; /* preparation time per unit */
} OrderItem;

typedef struct Order {
    int order_id;
    char customer_name[CUSTOMER_NAME_LEN];
    int is_staff;        /* 1 = staff priority, 0 = student/regular */
    int arrival_minute;  /* minutes since the canteen opened */
    OrderItem items[ORDER_MAX_LINES];
    int item_count;
    double total_amount;
    int total_prep_time; /* sum(quantity * item prep time) in minutes */
    struct Order *next;
} Order;

typedef struct {
    Order *head;      /* next order to serve; highest priority, oldest ID */
    int count;
    int next_order_id; /* auto-incrementing FIFO tie-breaker */
} OrderQueue;

/* O(1). */
void order_queue_init(OrderQueue *queue);

/* Free every pending order. Pending orders are not counted as completed. */
void order_queue_destroy(OrderQueue *queue);

/*
 * Take ownership of a heap-allocated order and insert it in priority order.
 * The queue assigns order->order_id.
 * Returns 0 on success, -1 on invalid arguments.
 */
int order_queue_push(OrderQueue *queue, Order *order);

/* Unlink and return the next order. Caller must order_free() it. O(1). */
Order *order_queue_pop(OrderQueue *queue);

/* Borrowed pointer to the next order without removing it. O(1). */
const Order *order_queue_peek(const OrderQueue *queue);

/* O(1). */
int order_queue_count(const OrderQueue *queue);

/* Allocate a zeroed order (items added separately). Returns NULL on OOM. */
Order *order_create(const char *customer_name, int is_staff, int arrival_minute);

/*
 * Snapshot a menu item into the order and recalculate totals.
 * Quantities for the same item are merged. O(k), k <= ORDER_MAX_LINES.
 * Returns 0 on success, -1 if the order is full or arguments are invalid.
 */
int order_add_item(Order *order, const MenuItem *menu_item, int quantity);

/* Free one order node. Safe with NULL. */
void order_free(Order *order);

/*
 * Kitchen timeline helpers for a single kitchen:
 *   service start = max(kitchen_free_minute, arrival_minute)
 *   wait          = service start - arrival_minute
 *   finish        = service start + total_prep_time
 * These functions are O(1).
 */
int order_service_start(const Order *order, int kitchen_free_minute);
int order_wait_minutes(const Order *order, int kitchen_free_minute);
int order_finish_minute(const Order *order, int kitchen_free_minute);

#endif /* ORDER_QUEUE_H */
