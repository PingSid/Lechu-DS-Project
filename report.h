#ifndef REPORT_H
#define REPORT_H

/*
 * report.h - Live daily sales aggregation and the sample-day wait simulator.
 *
 * The live Report owns no heap memory: it keeps a fixed table of per-item
 * sales (max REPORT_MAX_ITEMS distinct items). Order completion is O(k),
 * where k is the number of invoice lines (k <= ORDER_MAX_LINES).
 *
 * The simulator is deliberately isolated from live state. It builds orders
 * from menu snapshots in a throwaway priority queue and frees them as they
 * are served, so running a simulation never changes the live queue or sales.
 */

#include "order_queue.h"

#define REPORT_MAX_ITEMS 128
#define SIM_MAX_ORDERS 32

typedef struct {
    int item_id;
    char name[MENU_NAME_LEN];
    int quantity;
    double revenue;
} SalesItem;

typedef struct {
    int completed_orders;
    int total_items_sold;
    int total_wait_minutes;
    double total_revenue;
    SalesItem items[REPORT_MAX_ITEMS];
    int item_count;
} Report;

typedef struct {
    int order_id;
    char customer_name[CUSTOMER_NAME_LEN];
    int is_staff;
    int arrival_minute;
    int service_start;
    int wait_minutes;
    int prep_minutes;
    int finish_minute;
    int item_units;
    double total_amount;
} SimOrderResult;

typedef struct {
    SimOrderResult orders[SIM_MAX_ORDERS];
    int order_count;
    int staff_orders;
    int student_orders;
    int peak_wait_minutes;
    int peak_order_id;
    char peak_customer[CUSTOMER_NAME_LEN];
    int peak_service_start;
    int total_wait_minutes;
    int kitchen_closed_minute;
    double total_revenue;
} SimulationResult;

/* O(1). */
void report_init(Report *report);

/* Add one completed order and its measured queue wait to the ledger. O(k). */
void report_record_completed(Report *report, const Order *order, int wait_minutes);

/* Best seller by units, revenue as tie-breaker. NULL when no sales exist. */
const SalesItem *report_most_popular(const Report *report);

/* Return 0.0 when there are no completed orders. O(1). */
double report_average_order_value(const Report *report);
double report_average_wait(const Report *report);

/*
 * Run the built-in deterministic 15-order sample day.
 *
 * Model: one kitchen, non-pre-emptive priority scheduling. Orders become
 * available at their arrival_minute; whenever the kitchen is free the
 * highest-priority (staff first, then lowest order ID) arrived order starts.
 * Wait is service_start - arrival_minute, so a late arrival that finds an
 * idle kitchen has zero wait.
 *
 * Returns 0 on success (including an empty menu, in which case
 * result->order_count == 0) or -1 on allocation failure.
 */
int report_simulate_sample_day(const Menu *menu, SimulationResult *result);

#endif /* REPORT_H */
