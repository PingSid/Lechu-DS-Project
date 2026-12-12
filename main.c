#include "menu.h"
#include "order_queue.h"
#include "report.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* ------------------------------------------------------------------------- */
/* Presentation helpers (all terminal I/O lives in this file)                */
/* ------------------------------------------------------------------------- */

static int g_use_color = 1;
static int g_input_eof = 0;

#define C_RESET (g_use_color ? "\x1b[0m" : "")
#define C_BOLD  (g_use_color ? "\x1b[1m" : "")
#define C_DIM   (g_use_color ? "\x1b[2m" : "")
#define C_CYAN  (g_use_color ? "\x1b[36m" : "")
#define C_GREEN (g_use_color ? "\x1b[32m" : "")
#define C_YELLOW (g_use_color ? "\x1b[33m" : "")
#define C_RED   (g_use_color ? "\x1b[31m" : "")

typedef struct {
    Menu menu;
    OrderQueue queue;
    Report report;
    int kitchen_free_minute;
    int next_arrival_minute;
} Canteen;

static void ui_enable_ansi(void)
{
#if defined(_WIN32)
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;

    if (output != INVALID_HANDLE_VALUE && GetConsoleMode(output, &mode) != 0) {
        mode |= 0x0004u; /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */
        (void)SetConsoleMode(output, mode);
    }
#endif
}

static void ui_configure(void)
{
    if (getenv("NO_COLOR") != NULL) {
        g_use_color = 0;
    }
    if (g_use_color) {
        ui_enable_ansi();
    }
}

static void ui_banner(void)
{
    printf("\n%s  ==========================================================================%s\n",
           C_CYAN, C_RESET);
    printf("%s   CANTEEN ORDER MANAGEMENT SYSTEM%s\n", C_BOLD, C_RESET);
    printf("%s   Linked-list menu | Staff-first priority queue | Sales reports%s\n",
           C_DIM, C_RESET);
    printf("%s  ==========================================================================%s\n",
           C_CYAN, C_RESET);
}

static void ui_section(const char *title)
{
    printf("\n%s  == %s ==%s\n", C_CYAN, title, C_RESET);
}

static void ui_option(int number, const char *label)
{
    printf("   %s[%d]%s %s\n", C_CYAN, number, C_RESET, label);
}

static void ui_ok(const char *message)
{
    printf("%s  [OK] %s%s\n", C_GREEN, message, C_RESET);
}

static void ui_error(const char *message)
{
    printf("%s  [ERROR] %s%s\n", C_RED, message, C_RESET);
}

static void ui_info(const char *message)
{
    printf("%s  [INFO] %s%s\n", C_YELLOW, message, C_RESET);
}

static void ui_table_rule(const int widths[], int count)
{
    int i;

    printf("%s", C_DIM);
    for (i = 0; i < count; ++i) {
        int j;
        putchar('+');
        for (j = 0; j < widths[i] + 2; ++j) {
            putchar('-');
        }
    }
    printf("+%s\n", C_RESET);
}

/* ------------------------------------------------------------------------- */
/* Safe input helpers: invalid text never leaves data in the buffer.         */
/* ------------------------------------------------------------------------- */

static int read_line(const char *prompt, char *buffer, size_t capacity)
{
    size_t length;
    int ch;

    printf("  %s%s%s", C_DIM, prompt, C_RESET);
    fflush(stdout);

    if (fgets(buffer, (int)capacity, stdin) == NULL) {
        g_input_eof = 1;
        return 0;
    }

    length = strlen(buffer);
    if (length > 0 && buffer[length - 1] == '\n') {
        buffer[length - 1] = '\0';
    } else {
        /* Input was longer than the buffer: discard the rest of the line. */
        while ((ch = getchar()) != '\n' && ch != EOF) {
        }
    }

    length = strlen(buffer);
    if (length > 0 && buffer[length - 1] == '\r') {
        buffer[length - 1] = '\0';
    }
    return 1;
}

static void trim_whitespace(char *text)
{
    char *start = text;
    char *end;
    size_t length;

    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }

    length = strlen(start);
    end = start + length;
    while (end > start && isspace((unsigned char)end[-1])) {
        end--;
    }
    *end = '\0';

    if (start != text) {
        memmove(text, start, (size_t)(end - start) + 1);
    }
}

static int read_int(const char *prompt, int minimum, int maximum, int *value)
{
    char buffer[128];

    for (;;) {
        char *end = NULL;
        long parsed;

        if (!read_line(prompt, buffer, sizeof(buffer))) {
            return 0;
        }

        errno = 0;
        parsed = strtol(buffer, &end, 10);
        while (end != NULL && isspace((unsigned char)*end)) {
            end++;
        }

        if (errno == 0 && end != buffer && end != NULL && *end == '\0' &&
            parsed >= (long)minimum && parsed <= (long)maximum) {
            *value = (int)parsed;
            return 1;
        }

        printf("%s  [ERROR] Enter a whole number from %d to %d.%s\n",
               C_RED, minimum, maximum, C_RESET);
    }
}

static int read_double(const char *prompt, double minimum, double maximum,
                       double *value)
{
    char buffer[128];

    for (;;) {
        char *end = NULL;
        double parsed;

        if (!read_line(prompt, buffer, sizeof(buffer))) {
            return 0;
        }

        errno = 0;
        parsed = strtod(buffer, &end);
        while (end != NULL && isspace((unsigned char)*end)) {
            end++;
        }

        if (errno == 0 && end != buffer && end != NULL && *end == '\0' &&
            parsed >= minimum && parsed <= maximum) {
            *value = parsed;
            return 1;
        }

        printf("%s  [ERROR] Enter a number from %.2f to %.2f.%s\n",
               C_RED, minimum, maximum, C_RESET);
    }
}

static int read_text(const char *prompt, char *destination, size_t capacity,
                     int allow_empty)
{
    char buffer[256];

    for (;;) {
        size_t length;

        if (!read_line(prompt, buffer, sizeof(buffer))) {
            return 0;
        }
        trim_whitespace(buffer);

        length = strlen(buffer);
        if (length == 0 && !allow_empty) {
            ui_error("This field cannot be empty.");
            continue;
        }
        if (length >= capacity) {
            printf("%s  [ERROR] Maximum length is %d characters.%s\n",
                   C_RED, (int)capacity - 1, C_RESET);
            continue;
        }

        memcpy(destination, buffer, length + 1);
        return 1;
    }
}

static int read_yes_no(const char *prompt, int *answer)
{
    char buffer[16];

    for (;;) {
        size_t length;

        if (!read_line(prompt, buffer, sizeof(buffer))) {
            return 0;
        }
        trim_whitespace(buffer);
        length = strlen(buffer);

        if (length == 1 && tolower((unsigned char)buffer[0]) == 'y') {
            *answer = 1;
            return 1;
        }
        if (length == 1 && tolower((unsigned char)buffer[0]) == 'n') {
            *answer = 0;
            return 1;
        }
        ui_error("Please answer 'y' or 'n'.");
    }
}

/* ------------------------------------------------------------------------- */
/* Menu screens                                                              */
/* ------------------------------------------------------------------------- */

static void print_menu(const Menu *menu)
{
    static const int widths[] = {4, 24, 10, 8, 6};
    const MenuItem *item;

    ui_section("MENU  (prices in INR / Rs.)");
    if (menu->count == 0) {
        ui_info("The menu is empty. Add an item from Menu Management.");
        return;
    }

    ui_table_rule(widths, 5);
    printf("%s| %-4s | %-24s | %10s | %8s | %6s |%s\n",
           C_BOLD, "ID", "Item", "Price", "Prep", "Sold", C_RESET);
    ui_table_rule(widths, 5);

    for (item = menu->head; item != NULL; item = item->next) {
        printf("| %-4d | %-24.24s | %10.2f | %4d min | %6d |\n",
               item->id, item->name, item->price,
               item->prep_time_mins, item->total_sold);
    }

    ui_table_rule(widths, 5);
    printf("%s  %d item(s) available.%s\n", C_DIM, menu->count, C_RESET);
}

static void print_item_details(const MenuItem *item)
{
    ui_section("ITEM DETAILS");
    printf("  %sID%s        : %d\n", C_DIM, C_RESET, item->id);
    printf("  %sName%s      : %s\n", C_DIM, C_RESET, item->name);
    printf("  %sPrice%s     : Rs. %.2f\n", C_DIM, C_RESET, item->price);
    printf("  %sPrep time%s : %d minute(s)\n", C_DIM, C_RESET,
           item->prep_time_mins);
    printf("  %sSold%s      : %d\n", C_DIM, C_RESET, item->total_sold);
}

static void action_view_menu(const Canteen *app)
{
    print_menu(&app->menu);
}

static void action_add_menu_item(Canteen *app)
{
    char name[MENU_NAME_LEN];
    char prompt[96];
    int id;
    int prep_time;
    double price;
    MenuStatus status;

    snprintf(prompt, sizeof(prompt), "New item ID (next unused is %d): ",
             menu_max_id(&app->menu) + 1);
    if (!read_int(prompt, 1, MENU_MAX_ID, &id)) {
        return;
    }
    if (menu_find(&app->menu, id) != NULL) {
        ui_error("That ID is already in use.");
        return;
    }
    if (!read_text("Item name: ", name, sizeof(name), 0)) {
        return;
    }
    if (!read_double("Price in Rs. (0.01 - 100000): ", 0.01, 100000.0,
                     &price)) {
        return;
    }
    if (!read_int("Preparation time in minutes (1-240): ", 1, 240,
                  &prep_time)) {
        return;
    }

    status = menu_add(&app->menu, id, name, price, prep_time);
    if (status == MENU_OK) {
        printf("%s  [OK] Item #%d \"%s\" added.%s\n",
               C_GREEN, id, name, C_RESET);
    } else if (status == MENU_ERR_DUPLICATE) {
        ui_error("That ID is already in use.");
    } else if (status == MENU_ERR_MEMORY) {
        ui_error("Out of memory; the item was not added.");
    } else {
        ui_error("The item details are invalid.");
    }
}

static void action_update_menu_item(Canteen *app)
{
    char name[MENU_NAME_LEN];
    int id;
    int prep_time;
    double price;
    const MenuItem *item;
    MenuStatus status;

    if (!read_int("Item ID to update: ", 1, MENU_MAX_ID, &id)) {
        return;
    }
    item = menu_find(&app->menu, id);
    if (item == NULL) {
        ui_error("No menu item has that ID.");
        return;
    }

    print_item_details(item);
    ui_info("Enter all replacement details below.");

    if (!read_text("New name: ", name, sizeof(name), 0)) {
        return;
    }
    if (!read_double("New price in Rs.: ", 0.01, 100000.0, &price)) {
        return;
    }
    if (!read_int("New prep time in minutes (1-240): ", 1, 240,
                  &prep_time)) {
        return;
    }

    status = menu_update(&app->menu, id, name, price, prep_time);
    if (status == MENU_OK) {
        ui_ok("Menu item updated. Existing orders keep their old price snapshot.");
    } else if (status == MENU_ERR_NOT_FOUND) {
        ui_error("No menu item has that ID.");
    } else {
        ui_error("The supplied details are invalid.");
    }
}

static void action_delete_menu_item(Canteen *app)
{
    int id;
    int confirm = 0;
    const MenuItem *item;
    MenuStatus status;

    if (!read_int("Item ID to delete: ", 1, MENU_MAX_ID, &id)) {
        return;
    }
    item = menu_find(&app->menu, id);
    if (item == NULL) {
        ui_error("No menu item has that ID.");
        return;
    }

    print_item_details(item);
    if (!read_yes_no("Delete this item permanently? (y/n): ", &confirm)) {
        return;
    }
    if (!confirm) {
        ui_info("Delete cancelled.");
        return;
    }

    status = menu_delete(&app->menu, id);
    if (status == MENU_OK) {
        ui_ok("Menu item deleted. Pending orders still hold their price snapshot.");
    } else {
        ui_error("Could not delete the item.");
    }
}

static void action_search_menu_item(const Canteen *app)
{
    int id;
    const MenuItem *item;

    if (!read_int("Search item ID: ", 1, MENU_MAX_ID, &id)) {
        return;
    }
    item = menu_find(&app->menu, id);
    if (item == NULL) {
        ui_error("No menu item matches that ID.");
        return;
    }
    print_item_details(item);
}

static void menu_management_screen(Canteen *app)
{
    for (;;) {
        int choice = 0;

        if (g_input_eof) {
            return;
        }

        ui_section("MENU MANAGEMENT");
        ui_option(1, "Display the full menu");
        ui_option(2, "Add a menu item");
        ui_option(3, "Update a menu item");
        ui_option(4, "Delete a menu item");
        ui_option(5, "Search by item ID");
        ui_option(0, "Back to main menu");

        if (!read_int("\nSelect an option: ", 0, 5, &choice)) {
            return;
        }

        switch (choice) {
        case 1:
            action_view_menu(app);
            break;
        case 2:
            action_add_menu_item(app);
            break;
        case 3:
            action_update_menu_item(app);
            break;
        case 4:
            action_delete_menu_item(app);
            break;
        case 5:
            action_search_menu_item(app);
            break;
        case 0:
            return;
        default:
            break;
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Order screens                                                             */
/* ------------------------------------------------------------------------- */

static void print_order_lines(const Order *order)
{
    int i;

    for (i = 0; i < order->item_count; ++i) {
        const OrderItem *line = &order->items[i];
        printf("   %3d x %-28.28s @ %10.2f = %12.2f\n",
               line->quantity, line->name, line->unit_price,
               line->unit_price * line->quantity);
    }
}

static void action_place_order(Canteen *app)
{
    char name[CUSTOMER_NAME_LEN];
    int is_staff = 0;
    int item_id;
    int quantity;
    int arrival;
    int ahead = 0;
    Order *order;
    const Order *current;

    if (app->menu.count == 0) {
        ui_error("The menu is empty. Add at least one item first.");
        return;
    }

    print_menu(&app->menu);
    if (!read_text("Customer name: ", name, sizeof(name), 0)) {
        return;
    }
    if (!read_yes_no("Staff priority order? (y/n): ", &is_staff)) {
        return;
    }

    arrival = app->next_arrival_minute;
    order = order_create(name, is_staff, arrival);
    if (order == NULL) {
        ui_error("Out of memory; the order could not be created.");
        return;
    }

    ui_info("Enter item IDs from the menu. Enter 0 when the order is complete.");
    for (;;) {
        const MenuItem *item;

        if (!read_int("Item ID (0 to finish): ", 0, MENU_MAX_ID, &item_id)) {
            order_free(order);
            return;
        }
        if (item_id == 0) {
            break;
        }

        item = menu_find(&app->menu, item_id);
        if (item == NULL) {
            ui_error("No menu item has that ID.");
            continue;
        }

        if (!read_int("Quantity (1-20): ", 1, 20, &quantity)) {
            order_free(order);
            return;
        }

        if (order_add_item(order, item, quantity) != 0) {
            ui_error("Could not add that line (order limit or quantity limit).");
        } else {
            printf("%s  [OK] %d x %s added.%s\n",
                   C_GREEN, quantity, item->name, C_RESET);
        }
    }

    if (order->item_count == 0) {
        ui_info("No items were added; the order was cancelled.");
        order_free(order);
        return;
    }

    if (order_queue_push(&app->queue, order) != 0) {
        ui_error("Could not queue the order.");
        order_free(order);
        return;
    }

    app->next_arrival_minute = arrival + 3;

    for (current = order_queue_peek(&app->queue);
         current != NULL && current != order;
         current = current->next) {
        ahead++;
    }

    ui_section("ORDER ACCEPTED");
    printf("  Order ID   : #%d\n", order->order_id);
    printf("  Customer   : %s (%s)\n", order->customer_name,
           order->is_staff ? "STAFF priority" : "Student/regular");
    printf("  Arrival    : minute %d\n", order->arrival_minute);
    printf("  Prep time  : %d minute(s)\n", order->total_prep_time);
    printf("  Ahead in Q : %d order(s)\n", ahead);
    print_order_lines(order);
    printf("  %sTOTAL      : Rs. %.2f%s\n", C_BOLD,
           order->total_amount, C_RESET);
    printf("%s  Staff orders are served before student orders; FIFO is kept "
           "inside each priority group.%s\n", C_DIM, C_RESET);
}

static void action_view_queue(const Canteen *app)
{
    static const int widths[] = {3, 6, 18, 7, 4, 4, 8, 12};
    const Order *current;
    int position = 1;
    int free_at = app->kitchen_free_minute;

    ui_section("PENDING ORDER QUEUE  (in exact service order)");
    if (app->queue.count == 0) {
        ui_info("No pending orders. The kitchen is idle.");
        return;
    }

    ui_table_rule(widths, 8);
    printf("%s| %3s | %-6s | %-18s | %-7s | %4s | %4s | %8s | %12s |%s\n",
           C_BOLD, "Pos", "Order", "Customer", "Type", "Arr", "Prep",
           "Est wait", "Amount", C_RESET);
    ui_table_rule(widths, 8);

    /*
     * The queue is already in service order. Walking it while advancing a
     * local kitchen-free clock gives an exact wait estimate for the current
     * queue if no new orders arrive.
     */
    for (current = order_queue_peek(&app->queue);
         current != NULL;
         current = current->next) {
        int start = order_service_start(current, free_at);
        int wait = start - current->arrival_minute;

        printf("| %3d | #%-5d | %-18.18s | %-7s | %4d | %3dm | %7dm | %12.2f |\n",
               position, current->order_id, current->customer_name,
               current->is_staff ? "STAFF" : "STUDENT",
               current->arrival_minute, current->total_prep_time,
               wait, current->total_amount);
        free_at = start + current->total_prep_time;
        position++;
    }

    ui_table_rule(widths, 8);
    printf("%s  %d pending order(s). Est wait assumes no further arrivals.%s\n",
           C_DIM, app->queue.count, C_RESET);
}

static void action_complete_next(Canteen *app)
{
    Order *order;
    int start;
    int wait;
    int finish;
    int i;

    order = order_queue_pop(&app->queue);
    if (order == NULL) {
        ui_info("There are no pending orders to complete.");
        return;
    }

    start = order_service_start(order, app->kitchen_free_minute);
    wait = start - order->arrival_minute;
    finish = start + order->total_prep_time;

    app->kitchen_free_minute = finish;
    if (app->next_arrival_minute < finish) {
        app->next_arrival_minute = finish;
    }

    ui_section("ORDER COMPLETED  (served next by priority)");
    printf("  Order ID   : #%d\n", order->order_id);
    printf("  Customer   : %s (%s)\n", order->customer_name,
           order->is_staff ? "STAFF" : "STUDENT");
    printf("  Arrived    : minute %d\n", order->arrival_minute);
    printf("  Kitchen    : started minute %d, ready minute %d\n", start, finish);
    printf("  Queue wait : %d minute(s)\n", wait);
    printf("  Prep time  : %d minute(s)\n", order->total_prep_time);
    print_order_lines(order);
    printf("  %sTOTAL      : Rs. %.2f%s\n", C_BOLD,
           order->total_amount, C_RESET);

    for (i = 0; i < order->item_count; ++i) {
        menu_record_sale(&app->menu, order->items[i].item_id,
                         order->items[i].quantity);
    }
    report_record_completed(&app->report, order, wait);

    printf("%s  Kitchen is free from minute %d. Order added to daily sales.%s\n",
           C_DIM, app->kitchen_free_minute, C_RESET);

    order_free(order);
}

static void action_daily_report(const Canteen *app)
{
    static const int widths[] = {4, 24, 6, 12};
    const SalesItem *popular;
    int i;

    ui_section("DAILY SALES REPORT");

    if (app->report.completed_orders == 0) {
        ui_info("No orders have been completed yet today.");
        printf("%s  Complete an order to populate the sales report.%s\n",
               C_DIM, C_RESET);
        return;
    }

    printf("  %sCompleted orders%s : %d\n", C_DIM, C_RESET,
           app->report.completed_orders);
    printf("  %sTotal revenue%s    : Rs. %.2f\n", C_DIM, C_RESET,
           app->report.total_revenue);
    printf("  %sItems sold%s       : %d\n", C_DIM, C_RESET,
           app->report.total_items_sold);
    printf("  %sAvg order value%s  : Rs. %.2f\n", C_DIM, C_RESET,
           report_average_order_value(&app->report));
    printf("  %sAvg queue wait%s   : %.1f minute(s)\n", C_DIM, C_RESET,
           report_average_wait(&app->report));

    popular = report_most_popular(&app->report);
    if (popular != NULL) {
        printf("  %sMost popular%s     : %s (%d sold)\n", C_DIM, C_RESET,
               popular->name, popular->quantity);
    }

    ui_section("ITEM-WISE SALES");
    ui_table_rule(widths, 4);
    printf("%s| %-4s | %-24s | %6s | %12s |%s\n",
           C_BOLD, "ID", "Item", "Units", "Revenue", C_RESET);
    ui_table_rule(widths, 4);

    for (i = 0; i < app->report.item_count; ++i) {
        const SalesItem *sale = &app->report.items[i];
        printf("| %-4d | %-24.24s | %6d | %12.2f |\n",
               sale->item_id, sale->name, sale->quantity, sale->revenue);
    }

    ui_table_rule(widths, 4);
    printf("%s  Revenue is based on the price at the time each order was "
           "placed.%s\n", C_DIM, C_RESET);
}

static void action_simulate_day(const Canteen *app)
{
    static const int widths[] = {3, 6, 18, 7, 4, 4, 8, 5, 4};
    SimulationResult sim;
    int i;

    if (report_simulate_sample_day(&app->menu, &sim) != 0) {
        ui_error("The simulation could not allocate memory.");
        return;
    }

    ui_section("SIMULATED SAMPLE DAY - PEAK WAITING TIME");
    if (sim.order_count == 0) {
        ui_info("The sample dishes are missing from the menu. Add the demo "
                "items and try again.");
        return;
    }

    printf("%s  15 scheduled arrivals with a lunch rush around minutes "
           "62-83. Rows are in service order.%s\n", C_DIM, C_RESET);
    printf("%s  Wait = kitchen start - arrival. Staff jump ahead of students; "
           "FIFO within each group.%s\n", C_DIM, C_RESET);

    ui_table_rule(widths, 9);
    printf("%s| %3s | %-6s | %-18s | %-7s | %4s | %4s | %8s | %5s | %-4s |%s\n",
           C_BOLD, "#", "Order", "Customer", "Type", "Arr", "Prep",
           "Wait", "Ready", "Peak", C_RESET);
    ui_table_rule(widths, 9);

    for (i = 0; i < sim.order_count; ++i) {
        const SimOrderResult *entry = &sim.orders[i];
        int is_peak = entry->order_id == sim.peak_order_id;
        const char *color = is_peak ? C_YELLOW : "";

        printf("%s| %3d | #%-5d | %-18.18s | %-7s | %4d | %3dm | %7dm | %5d | %-4s |%s\n",
               color, i + 1, entry->order_id, entry->customer_name,
               entry->is_staff ? "STAFF" : "STUDENT",
               entry->arrival_minute, entry->prep_minutes,
               entry->wait_minutes, entry->finish_minute,
               is_peak ? "*" : "", C_RESET);
    }

    ui_table_rule(widths, 9);

    printf("  %-17s: %d order(s) (%d staff, %d student)\n",
           "Orders served", sim.order_count, sim.staff_orders,
           sim.student_orders);
    printf("  %-17s: %.1f minute(s)\n", "Average wait",
           (double)sim.total_wait_minutes / (double)sim.order_count);
    printf("  %s%-17s%s: %d minute(s), Order #%d (%s), started minute %d\n",
           C_YELLOW, "PEAK WAIT", C_RESET, sim.peak_wait_minutes,
           sim.peak_order_id, sim.peak_customer, sim.peak_service_start);
    printf("  %-17s: Rs. %.2f\n", "Simulated revenue",
           sim.total_revenue);
    printf("  %-17s: minute %d\n", "Kitchen closed",
           sim.kitchen_closed_minute);
    printf("%s  Simulation only: live queue, menu totals and sales are "
           "unchanged.%s\n", C_DIM, C_RESET);

    if (sim.order_count < 15) {
        ui_info("Some sample orders were skipped because their dishes were "
                "deleted from the menu.");
    }
}

/* ------------------------------------------------------------------------- */
/* Main menu / entry point                                                   */
/* ------------------------------------------------------------------------- */

static void print_main_menu(const Canteen *app)
{
    ui_section("MAIN MENU");
    ui_option(1, "Menu management (view / add / update / delete / search)");
    ui_option(2, "Place an order");
    ui_option(3, "View the pending priority queue");
    ui_option(4, "Process / complete the next order");
    ui_option(5, "Daily sales report");
    ui_option(6, "Simulate sample day & peak waiting time");
    ui_option(0, "Exit");

    printf("\n%s  Pending: %d | Completed: %d | Kitchen available at minute %d%s\n",
           C_DIM, app->queue.count, app->report.completed_orders,
           app->kitchen_free_minute, C_RESET);
}

int main(void)
{
    Canteen app;
    int choice = 0;

    ui_configure();
    menu_init(&app.menu);
    order_queue_init(&app.queue);
    report_init(&app.report);
    app.kitchen_free_minute = 0;
    app.next_arrival_minute = 0;

    if (!menu_seed(&app.menu)) {
        fprintf(stderr, "Fatal: could not build the demo menu (out of memory).\n");
        menu_destroy(&app.menu);
        return EXIT_FAILURE;
    }

    ui_banner();
    print_menu(&app.menu);

    while (!g_input_eof) {
        print_main_menu(&app);
        if (!read_int("\nSelect an option: ", 0, 6, &choice)) {
            break;
        }

        switch (choice) {
        case 1:
            menu_management_screen(&app);
            break;
        case 2:
            action_place_order(&app);
            break;
        case 3:
            action_view_queue(&app);
            break;
        case 4:
            action_complete_next(&app);
            break;
        case 5:
            action_daily_report(&app);
            break;
        case 6:
            action_simulate_day(&app);
            break;
        case 0:
            g_input_eof = 1;
            break;
        default:
            break;
        }
    }

    printf("\n%s  Closing canteen... pending orders freed, menu freed. "
           "Have a nice day!%s\n", C_GREEN, C_RESET);
    order_queue_destroy(&app.queue);
    menu_destroy(&app.menu);
    return EXIT_SUCCESS;
}
