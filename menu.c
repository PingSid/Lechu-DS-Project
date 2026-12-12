#include "menu.h"

#include <stdlib.h>
#include <string.h>

/* Copy a NUL-terminated name into a fixed-size buffer without overrunning it. */
static void menu_copy_name(char *destination, size_t capacity, const char *source)
{
    size_t length = strlen(source);

    if (length >= capacity) {
        length = capacity - 1;
    }
    memcpy(destination, source, length);
    destination[length] = '\0';
}

static int menu_input_is_valid(const char *name, double price, int prep_time_mins)
{
    if (name == NULL || name[0] == '\0') {
        return 0;
    }
    if (strlen(name) >= MENU_NAME_LEN) {
        return 0;
    }
    if (price <= 0.0 || prep_time_mins <= 0 || prep_time_mins > 240) {
        return 0;
    }
    return 1;
}

void menu_init(Menu *menu)
{
    if (menu == NULL) {
        return;
    }
    menu->head = NULL;
    menu->count = 0;
}

void menu_destroy(Menu *menu)
{
    MenuItem *current;

    if (menu == NULL) {
        return;
    }

    /*
     * Save "next" before free(): reading victim->next after free() would be
     * a use-after-free. Each node is visited exactly once, so this is O(n).
     */
    current = menu->head;
    while (current != NULL) {
        MenuItem *next = current->next;
        free(current);
        current = next;
    }

    menu->head = NULL;
    menu->count = 0;
}

MenuStatus menu_add(Menu *menu, int id, const char *name,
                    double price, int prep_time_mins)
{
    MenuItem **link;
    MenuItem *item;

    if (menu == NULL || id <= 0 || id > MENU_MAX_ID ||
        !menu_input_is_valid(name, price, prep_time_mins)) {
        return MENU_ERR_INVALID;
    }

    /*
     * "link" points at the pointer that must eventually point to the new
     * node. Walking it to the first node with a larger ID finds the sorted
     * insertion position without needing a separate "previous" pointer.
     */
    link = &menu->head;
    while (*link != NULL && (*link)->id < id) {
        link = &(*link)->next;
    }

    if (*link != NULL && (*link)->id == id) {
        return MENU_ERR_DUPLICATE;
    }

    item = (MenuItem *)malloc(sizeof(*item));
    if (item == NULL) {
        return MENU_ERR_MEMORY;
    }

    item->id = id;
    menu_copy_name(item->name, sizeof(item->name), name);
    item->price = price;
    item->prep_time_mins = prep_time_mins;
    item->total_sold = 0;

    /* Splice the node between the previous node and *link. */
    item->next = *link;
    *link = item;
    menu->count++;

    return MENU_OK;
}

/*
 * Internal lookup used by the update/sale helpers and by the public
 * read-only wrapper. The const Menu protects the list handle, not the
 * individual nodes, so internal mutators can receive a mutable pointer.
 */
static MenuItem *menu_find_node(const Menu *menu, int id)
{
    MenuItem *current;

    if (menu == NULL || id <= 0) {
        return NULL;
    }

    current = menu->head;
    while (current != NULL) {
        if (current->id == id) {
            return current;
        }
        if (current->id > id) {
            return NULL;
        }
        current = current->next;
    }
    return NULL;
}

MenuStatus menu_update(Menu *menu, int id, const char *name,
                       double price, int prep_time_mins)
{
    MenuItem *item;

    if (menu == NULL || !menu_input_is_valid(name, price, prep_time_mins)) {
        return MENU_ERR_INVALID;
    }

    item = menu_find_node(menu, id);
    if (item == NULL) {
        return MENU_ERR_NOT_FOUND;
    }

    menu_copy_name(item->name, sizeof(item->name), name);
    item->price = price;
    item->prep_time_mins = prep_time_mins;
    return MENU_OK;
}

MenuStatus menu_delete(Menu *menu, int id)
{
    MenuItem **link;
    MenuItem *victim;

    if (menu == NULL || id <= 0) {
        return MENU_ERR_NOT_FOUND;
    }

    /* Same pointer-to-pointer technique as insertion, but here we unlink. */
    link = &menu->head;
    while (*link != NULL && (*link)->id != id) {
        if ((*link)->id > id) {
            return MENU_ERR_NOT_FOUND;
        }
        link = &(*link)->next;
    }

    if (*link == NULL) {
        return MENU_ERR_NOT_FOUND;
    }

    victim = *link;
    *link = victim->next; /* bypass the node */
    free(victim);
    menu->count--;
    return MENU_OK;
}

const MenuItem *menu_find(const Menu *menu, int id)
{
    return menu_find_node(menu, id);
}

void menu_record_sale(Menu *menu, int item_id, int quantity)
{
    MenuItem *item;

    if (quantity <= 0) {
        return;
    }

    item = menu_find_node(menu, item_id);
    if (item != NULL) {
        item->total_sold += quantity;
    }
}

int menu_seed(Menu *menu)
{
    static const struct {
        int id;
        const char *name;
        double price;
        int prep_time_mins;
    } demo_items[] = {
        {101, "Masala Dosa",        55.00,  8},
        {102, "Veg Fried Rice",     70.00, 10},
        {103, "Paneer Butter Masala", 110.00, 15},
        {104, "Chicken Biryani",   140.00, 18},
        {105, "Veg Sandwich",       40.00,  5},
        {106, "Samosa (2 pcs)",     25.00,  3},
        {107, "Filter Coffee",      20.00,  2},
        {108, "Canteen Thali",      90.00, 12}
    };
    size_t i;

    if (menu == NULL) {
        return 0;
    }

    for (i = 0; i < sizeof(demo_items) / sizeof(demo_items[0]); ++i) {
        if (menu_add(menu, demo_items[i].id, demo_items[i].name,
                     demo_items[i].price, demo_items[i].prep_time_mins) != MENU_OK) {
            return 0;
        }
    }
    return 1;
}

int menu_max_id(const Menu *menu)
{
    const MenuItem *current;
    int maximum = 0;

    if (menu == NULL) {
        return 0;
    }

    current = menu->head;
    while (current != NULL) {
        maximum = current->id; /* sorted: the final node holds the largest ID */
        current = current->next;
    }
    return maximum;
}
