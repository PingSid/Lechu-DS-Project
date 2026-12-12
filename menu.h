#ifndef MENU_H
#define MENU_H

/*
 * menu.h - Canteen menu catalogue.
 *
 * The catalogue is a SINGLY LINKED LIST kept sorted by item ID.
 * Keeping it sorted makes duplicate detection easy and makes searches
 * terminate early when the requested ID has been passed.
 *
 * Operations (n = number of menu items):
 *   menu_add....... O(n)   (find sorted insertion point)
 *   menu_update.... O(n)   (search + in-place edit)
 *   menu_delete.... O(n)   (search + unlink with a pointer-to-pointer)
 *   menu_find...... O(n)   (early exit because IDs are sorted)
 *   menu_destroy... O(n)
 */

#include <stddef.h>

#define MENU_NAME_LEN 48
#define MENU_MAX_ID 99999

typedef struct MenuItem {
    int id;
    char name[MENU_NAME_LEN];
    double price;
    int prep_time_mins;
    int total_sold;
    struct MenuItem *next; /* link to the next larger ID */
} MenuItem;

typedef struct {
    MenuItem *head; /* first item (smallest ID) */
    int count;
} Menu;

/* Status codes shared by the mutating menu operations. */
typedef enum {
    MENU_OK = 0,
    MENU_ERR_DUPLICATE,
    MENU_ERR_NOT_FOUND,
    MENU_ERR_INVALID,
    MENU_ERR_MEMORY
} MenuStatus;

/* Initialise an empty catalogue. O(1). */
void menu_init(Menu *menu);

/* Free every node. Safe on a NULL/zero-initialised struct. O(n). */
void menu_destroy(Menu *menu);

/*
 * Insert a new item at its sorted position. The item owns a malloc'd node;
 * ownership stays with the Menu and is released by menu_delete/destroy.
 * Returns MENU_OK on success.
 */
MenuStatus menu_add(Menu *menu, int id, const char *name,
                    double price, int prep_time_mins);

/* Update name/price/prep time of an existing item. ID and sales are kept. */
MenuStatus menu_update(Menu *menu, int id, const char *name,
                       double price, int prep_time_mins);

/* Remove an item and free its node. Returns MENU_ERR_NOT_FOUND if absent. */
MenuStatus menu_delete(Menu *menu, int id);

/* Borrowed read-only pointer to an item, or NULL. Do not free it. O(n). */
const MenuItem *menu_find(const Menu *menu, int id);

/* Add quantity to an item's total_sold counter. Unknown ID is a no-op. */
void menu_record_sale(Menu *menu, int item_id, int quantity);

/*
 * Populate a new, empty menu with eight demo items.
 * Returns 1 on success; on failure the caller may still destroy the
 * partially built menu.
 */
int menu_seed(Menu *menu);

/* Largest ID currently present (0 for an empty menu). Useful in the UI. */
int menu_max_id(const Menu *menu);

#endif /* MENU_H */
