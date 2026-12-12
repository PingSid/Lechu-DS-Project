#include "report.h"

#include <string.h>

static void report_copy_text(char *destination, size_t capacity, const char *source)
{
    size_t length = strlen(source);

    if (length >= capacity) {
        length = capacity - 1;
    }
    memcpy(destination, source, length);
    destination[length] = '\0';
}

void report_init(Report *report)
{
    if (report == NULL) {
        return;
    }
    memset(report, 0, sizeof(*report));
}

void report_record_completed(Report *report, const Order *order, int wait_minutes)
{
    int i;

    if (report == NULL || order == NULL) {
        return;
    }

    report->completed_orders++;
    report->total_revenue += order->total_amount;
    report->total_wait_minutes += wait_minutes > 0 ? wait_minutes : 0;

    for (i = 0; i < order->item_count; ++i) {
        const OrderItem *line = &order->items[i];
        SalesItem *sale = NULL;
        int j;

        report->total_items_sold += line->quantity;

        for (j = 0; j < report->item_count; ++j) {
            if (report->items[j].item_id == line->item_id) {
                sale = &report->items[j];
                break;
            }
        }

        if (sale == NULL && report->item_count < REPORT_MAX_ITEMS) {
            sale = &report->items[report->item_count++];
            sale->item_id = line->item_id;
            report_copy_text(sale->name, sizeof(sale->name), line->name);
            sale->quantity = 0;
            sale->revenue = 0.0;
        }

        if (sale != NULL) {
            sale->quantity += line->quantity;
            sale->revenue += line->unit_price * line->quantity;
        }
    }
}

const SalesItem *report_most_popular(const Report *report)
{
    const SalesItem *best = NULL;
    int i;

    if (report == NULL) {
        return NULL;
    }

    for (i = 0; i < report->item_count; ++i) {
        const SalesItem *candidate = &report->items[i];

        if (best == NULL ||
            candidate->quantity > best->quantity ||
            (candidate->quantity == best->quantity &&
             candidate->revenue > best->revenue)) {
            best = candidate;
        }
    }
    return best;
}

double report_average_order_value(const Report *report)
{
    if (report == NULL || report->completed_orders == 0) {
        return 0.0;
    }
    return report->total_revenue / (double)report->completed_orders;
}

double report_average_wait(const Report *report)
{
    if (report == NULL || report->completed_orders == 0) {
        return 0.0;
    }
    return (double)report->total_wait_minutes / (double)report->completed_orders;
}

/* ------------------------------------------------------------------------- */
/* Sample-day simulation                                                     */
/* ------------------------------------------------------------------------- */

typedef struct {
    int item_id;
    int quantity;
} SampleLine;

typedef struct {
    const char *customer_name;
    int is_staff;
    int arrival_minute;
    int line_count; /* 1 or 2 */
    SampleLine lines[2];
} SampleOrderSpec;

/*
 * Fifteen arrivals from opening to mid-afternoon. Arrival minutes are
 * strictly increasing so the simulator can feed the queue chronologically.
 * The cluster from minute 62 to 83 is the lunch-hour rush.
 */
static const SampleOrderSpec sample_day[] = {
    {"Aarav",      0,   0, 2, {{107, 1}, {106, 1}}}, /* coffee + samosa */
    {"Meera",      1,  15, 2, {{108, 1}, {107, 1}}}, /* thali + coffee  */
    {"Rohan",      0,  30, 2, {{105, 1}, {107, 1}}}, /* sandwich + coffee */
    {"Prof. Nair", 1,  48, 2, {{101, 1}, {107, 1}}}, /* dosa + coffee   */
    {"Ananya",     0,  62, 2, {{106, 2}, {107, 1}}}, /* samosa + coffee */
    {"Kabir",      0,  65, 1, {{102, 1}, {0, 0}}},   /* fried rice      */
    {"Ms. Rao",    1,  68, 1, {{108, 1}, {0, 0}}},   /* thali           */
    {"Isha",       0,  71, 1, {{105, 1}, {0, 0}}},   /* sandwich        */
    {"Dev",        0,  74, 2, {{107, 1}, {106, 1}}}, /* coffee + samosa */
    {"Priya",      0,  77, 1, {{101, 1}, {0, 0}}},   /* dosa            */
    {"Dr. Shah",   1,  80, 1, {{103, 1}, {0, 0}}},   /* paneer          */
    {"Arjun",      0,  83, 1, {{107, 1}, {0, 0}}},   /* coffee          */
    {"Neha",       0, 100, 1, {{108, 1}, {0, 0}}},   /* thali           */
    {"Mr. Iyer",   1, 120, 1, {{104, 1}, {0, 0}}},   /* biryani         */
    {"Vikram",     0, 135, 1, {{101, 1}, {0, 0}}}    /* dosa            */
};

/*
 * Build one order from a sample spec. Items deleted from the live menu are
 * simply skipped; if every line is unavailable the whole order is skipped.
 * out_of_memory distinguishes a true malloc failure from a skipped order.
 */
static Order *build_sample_order(const Menu *menu, const SampleOrderSpec *spec,
                                 int *out_of_memory)
{
    Order *order;
    int i;

    *out_of_memory = 0;
    order = order_create(spec->customer_name, spec->is_staff,
                         spec->arrival_minute);
    if (order == NULL) {
        *out_of_memory = 1;
        return NULL;
    }

    for (i = 0; i < spec->line_count; ++i) {
        const MenuItem *item = menu_find(menu, spec->lines[i].item_id);

        if (item != NULL) {
            (void)order_add_item(order, item, spec->lines[i].quantity);
        }
    }

    if (order->item_count == 0) {
        order_free(order);
        return NULL;
    }
    return order;
}

int report_simulate_sample_day(const Menu *menu, SimulationResult *result)
{
    OrderQueue queue;
    int spec_index = 0;
    int kitchen_free = 0;
    int spec_count;

    if (menu == NULL || result == NULL) {
        return -1;
    }

    memset(result, 0, sizeof(*result));
    order_queue_init(&queue);
    spec_count = (int)(sizeof(sample_day) / sizeof(sample_day[0]));

    /*
     * Event-driven timeline. Only orders whose arrival minute has been
     * reached are inserted into the priority queue, so a staff order that
     * arrives later cannot overtake a student already waiting.
     */
    while (spec_index < spec_count || order_queue_count(&queue) > 0) {
        while (spec_index < spec_count &&
               sample_day[spec_index].arrival_minute <= kitchen_free) {
            int out_of_memory = 0;
            Order *incoming = build_sample_order(menu, &sample_day[spec_index],
                                                 &out_of_memory);

            spec_index++;
            if (incoming == NULL) {
                if (out_of_memory) {
                    order_queue_destroy(&queue);
                    return -1;
                }
                continue; /* every sample item was deleted from the menu */
            }
            if (order_queue_push(&queue, incoming) != 0) {
                order_free(incoming);
                order_queue_destroy(&queue);
                return -1;
            }
        }

        if (order_queue_count(&queue) == 0) {
            if (spec_index >= spec_count) {
                break;
            }
            /* Kitchen is idle: jump forward to the next arrival. */
            kitchen_free = sample_day[spec_index].arrival_minute;
            continue;
        }

        {
            Order *order = order_queue_pop(&queue);
            SimOrderResult *entry;
            int start;
            int wait;
            int i;

            if (order == NULL || result->order_count >= SIM_MAX_ORDERS) {
                order_free(order);
                order_queue_destroy(&queue);
                return -1;
            }

            start = order_service_start(order, kitchen_free);
            wait = start - order->arrival_minute;
            entry = &result->orders[result->order_count];

            entry->order_id = order->order_id;
            report_copy_text(entry->customer_name, sizeof(entry->customer_name),
                             order->customer_name);
            entry->is_staff = order->is_staff;
            entry->arrival_minute = order->arrival_minute;
            entry->service_start = start;
            entry->wait_minutes = wait;
            entry->prep_minutes = order->total_prep_time;
            entry->finish_minute = start + order->total_prep_time;
            entry->item_units = 0;
            for (i = 0; i < order->item_count; ++i) {
                entry->item_units += order->items[i].quantity;
            }
            entry->total_amount = order->total_amount;

            if (order->is_staff) {
                result->staff_orders++;
            } else {
                result->student_orders++;
            }
            result->total_wait_minutes += wait;
            result->total_revenue += order->total_amount;
            result->kitchen_closed_minute = entry->finish_minute;
            result->order_count++;

            if (result->order_count == 1 ||
                wait > result->peak_wait_minutes) {
                result->peak_wait_minutes = wait;
                result->peak_order_id = order->order_id;
                result->peak_service_start = start;
                report_copy_text(result->peak_customer,
                                 sizeof(result->peak_customer),
                                 order->customer_name);
            }

            kitchen_free = entry->finish_minute;
            order_free(order);
        }
    }

    return 0;
}
