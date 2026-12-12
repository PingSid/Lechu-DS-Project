#include "order_queue.h"

#include <stdlib.h>
#include <string.h>

static void order_copy_text(char *destination, size_t capacity, const char *source)
{
    size_t length = strlen(source);

    if (length >= capacity) {
        length = capacity - 1;
    }
    memcpy(destination, source, length);
    destination[length] = '\0';
}

void order_queue_init(OrderQueue *queue)
{
    if (queue == NULL) {
        return;
    }
    queue->head = NULL;
    queue->count = 0;
    queue->next_order_id = ORDER_ID_START;
}

void order_queue_destroy(OrderQueue *queue)
{
    Order *current;

    if (queue == NULL) {
        return;
    }

    /* Save next before free: the node is invalid after free(). */
    current = queue->head;
    while (current != NULL) {
        Order *next = current->next;
        free(current);
        current = next;
    }

    queue->head = NULL;
    queue->count = 0;
}

int order_queue_push(OrderQueue *queue, Order *order)
{
    Order **link;

    if (queue == NULL || order == NULL) {
        return -1;
    }

    order->is_staff = order->is_staff ? 1 : 0;
    order->order_id = queue->next_order_id++;

    /*
     * IDs are assigned in enqueue order. For a new staff order this loop
     * skips existing staff (same priority) but stops at the first student;
     * for a new student it skips everyone. Inserting at that point places
     * the order after all equal-priority orders, giving strict FIFO.
     */
    link = &queue->head;
    while (*link != NULL && (*link)->is_staff >= order->is_staff) {
        link = &(*link)->next;
    }

    order->next = *link; /* link the tail of the new order to the rest */
    *link = order;       /* the previous node (or head) now points to it */
    queue->count++;
    return 0;
}

Order *order_queue_pop(OrderQueue *queue)
{
    Order *front;

    if (queue == NULL || queue->head == NULL) {
        return NULL;
    }

    front = queue->head;
    queue->head = front->next;
    front->next = NULL; /* detach so the caller owns a clean node */
    queue->count--;
    return front;
}

const Order *order_queue_peek(const OrderQueue *queue)
{
    if (queue == NULL) {
        return NULL;
    }
    return queue->head;
}

int order_queue_count(const OrderQueue *queue)
{
    return queue == NULL ? 0 : queue->count;
}

Order *order_create(const char *customer_name, int is_staff, int arrival_minute)
{
    Order *order;

    if (customer_name == NULL || customer_name[0] == '\0' ||
        strlen(customer_name) >= CUSTOMER_NAME_LEN || arrival_minute < 0) {
        return NULL;
    }

    order = (Order *)calloc(1, sizeof(*order));
    if (order == NULL) {
        return NULL;
    }

    order_copy_text(order->customer_name, sizeof(order->customer_name),
                    customer_name);
    order->is_staff = is_staff ? 1 : 0;
    order->arrival_minute = arrival_minute;
    return order;
}

int order_add_item(Order *order, const MenuItem *menu_item, int quantity)
{
    int i;

    if (order == NULL || menu_item == NULL ||
        quantity <= 0 || quantity > ORDER_ITEM_QTY_LIMIT) {
        return -1;
    }

    /* Merge repeated selections so one invoice line is shown per dish. */
    for (i = 0; i < order->item_count; ++i) {
        if (order->items[i].item_id == menu_item->id) {
            if (order->items[i].quantity + quantity > ORDER_ITEM_QTY_LIMIT) {
                return -1;
            }
            order->items[i].quantity += quantity;
            order->total_amount += menu_item->price * quantity;
            order->total_prep_time += menu_item->prep_time_mins * quantity;
            return 0;
        }
    }

    if (order->item_count >= ORDER_MAX_LINES) {
        return -1;
    }

    {
        OrderItem *line = &order->items[order->item_count];
        line->item_id = menu_item->id;
        order_copy_text(line->name, sizeof(line->name), menu_item->name);
        line->quantity = quantity;
        line->unit_price = menu_item->price;
        line->prep_time_mins = menu_item->prep_time_mins;
    }

    order->item_count++;
    order->total_amount += menu_item->price * quantity;
    order->total_prep_time += menu_item->prep_time_mins * quantity;
    return 0;
}

void order_free(Order *order)
{
    free(order);
}

int order_service_start(const Order *order, int kitchen_free_minute)
{
    if (order == NULL) {
        return kitchen_free_minute;
    }
    return kitchen_free_minute > order->arrival_minute
               ? kitchen_free_minute
               : order->arrival_minute;
}

int order_wait_minutes(const Order *order, int kitchen_free_minute)
{
    int start;

    if (order == NULL) {
        return 0;
    }

    start = order_service_start(order, kitchen_free_minute);
    return start - order->arrival_minute;
}

int order_finish_minute(const Order *order, int kitchen_free_minute)
{
    if (order == NULL) {
        return kitchen_free_minute;
    }
    return order_service_start(order, kitchen_free_minute) + order->total_prep_time;
}
