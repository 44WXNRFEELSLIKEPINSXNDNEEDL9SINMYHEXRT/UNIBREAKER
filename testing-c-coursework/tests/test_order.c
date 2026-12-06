#include "minitest.h"

#include <limits.h>

#include "unishop/order.h"

typedef struct {
    const char *label;
    us_order_status_t start;
    int (*action)(us_order_t *);
    int result;
    us_order_status_t end;
} transition_t;

static void check_transition(const transition_t *row) {
    us_order_t order = {.status = row->start};
    MT_ASSERT_INT_EQ(row->result, row->action(&order));
    MT_ASSERT_INT_EQ(row->end, order.status);
}

static void test_transition_cases(void) {
    static const transition_t cases[] = {
        {"NEW pay",       US_ORDER_NEW,       us_order_pay,    US_OK,        US_ORDER_PAID},
        {"NEW ship",      US_ORDER_NEW,       us_order_ship,   US_ERR_STATE, US_ORDER_NEW},
        {"NEW cancel",    US_ORDER_NEW,       us_order_cancel, US_OK,        US_ORDER_CANCELLED},
        {"PAID pay",      US_ORDER_PAID,      us_order_pay,    US_ERR_STATE, US_ORDER_PAID},
        {"PAID ship",     US_ORDER_PAID,      us_order_ship,   US_OK,        US_ORDER_SHIPPED},
        {"PAID cancel",   US_ORDER_PAID,      us_order_cancel, US_ERR_STATE, US_ORDER_PAID},
        {"SHIPPED pay",   US_ORDER_SHIPPED,   us_order_pay,    US_ERR_STATE, US_ORDER_SHIPPED},
        {"SHIPPED ship",  US_ORDER_SHIPPED,   us_order_ship,   US_ERR_STATE, US_ORDER_SHIPPED},
        {"SHIPPED cancel",US_ORDER_SHIPPED,   us_order_cancel, US_ERR_STATE, US_ORDER_SHIPPED},
        {"CANCELLED pay", US_ORDER_CANCELLED, us_order_pay,    US_ERR_STATE, US_ORDER_CANCELLED},
        {"CANCELLED ship",US_ORDER_CANCELLED, us_order_ship,   US_ERR_STATE, US_ORDER_CANCELLED},
        {"CANCELLED cancel",US_ORDER_CANCELLED,us_order_cancel,US_ERR_STATE, US_ORDER_CANCELLED},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        MT_RUN_NAMED(cases[i].label, check_transition(&cases[i]));
    }
}

static void test_order_arguments(void) {
    us_order_t order = {0};
    us_cart_t cart = {0};
    char name[US_USER_MAX + 1];
    memset(name, 'a', US_USER_MAX);
    name[US_USER_MAX] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_create(NULL, 1, "a", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_create(&order, 1, NULL, &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_create(&order, 1, "a", NULL, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_create(&order, 1, "", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_create(&order, 1, name, &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_pay(NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_ship(NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_cancel(NULL));
    order.cart.count = US_CART_MAX + 1;
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_order_cancel(&order));
}

static void integration_checkout_pay_and_ship(void) {
    us_order_t order = {0};
    us_cart_t cart = {0};
    us_product_t book;
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&book, " book ", "Testing", 5500, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &book, 1));
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 7, "student", &cart, "FIXED5", 0, 1000));
    MT_ASSERT_INT_EQ(5500, order.price.total);
    MT_ASSERT_INT_EQ(7, order.id);
    MT_ASSERT_STR_EQ("student", order.username);
    MT_ASSERT_INT_EQ(1, book.stock);
    MT_ASSERT_INT_EQ(0, cart.count);
    MT_ASSERT_INT_EQ(US_OK, us_order_pay(&order));
    MT_ASSERT_INT_EQ(US_OK, us_order_ship(&order));
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_cancel(&order));
    MT_ASSERT_INT_EQ(1, book.stock);
}

static void integration_reservation_rolls_back(void) {
    us_order_t order = {.id = 12};
    us_cart_t cart = {0};
    us_product_t a = {.sku = "A", .stock = 3};
    us_product_t b = {.sku = "B", .stock = 2};
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 3));
    MT_ASSERT_INT_EQ(US_ERR_STOCK, us_order_create(&order, 7, "a", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(3, a.stock);
    MT_ASSERT_INT_EQ(2, b.stock);
    MT_ASSERT_INT_EQ(2, cart.count);
    MT_ASSERT_INT_EQ(12, order.id);
}

static void integration_pricing_failure_does_not_reserve(void) {
    us_order_t order = {.id = 12};
    us_cart_t cart = {0};
    us_product_t book = {.sku = "A", .stock = 2};
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &book, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_create(&order, 7, "a", &cart, NULL, 0, -1));
    MT_ASSERT_INT_EQ(2, book.stock);
    MT_ASSERT_INT_EQ(12, order.id);
}

static void integration_snapshot_and_cancel(void) {
    us_order_t order = {0};
    us_cart_t cart = {0};
    us_product_t product = {.sku = "A", .name = "Original", .price_cents = 700, .stock = 3};
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 2));
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 1, "a", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(1, product.stock);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "Renamed", 800, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(1, order.cart.count);
    MT_ASSERT_INT_EQ(2, order.cart.lines[0].quantity);
    MT_ASSERT_STR_EQ("Original", order.cart.lines[0].product.name);
    MT_ASSERT_INT_EQ(700, order.cart.lines[0].product.price_cents);
    MT_ASSERT_INT_EQ(3, order.cart.lines[0].product.stock);
    MT_ASSERT_INT_EQ(US_OK, us_order_cancel(&order));
    MT_ASSERT_INT_EQ(3, product.stock);
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_cancel(&order));
    MT_ASSERT_INT_EQ(3, product.stock);
}

static void integration_cancel_rolls_back_on_restock_failure(void) {
    us_order_t order = {0};
    us_cart_t cart = {0};
    us_product_t a = {.sku = "A", .stock = 2};
    us_product_t b = {.sku = "B", .stock = 2};
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 1));
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 1, "a", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_OK, us_product_release(&b, INT_MAX - 1));
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_order_cancel(&order));
    MT_ASSERT_INT_EQ(US_ORDER_NEW, order.status);
    MT_ASSERT_INT_EQ(1, a.stock);
    MT_ASSERT_INT_EQ(INT_MAX, b.stock);
}

int main(void) {
    test_transition_cases();
    MT_RUN(test_order_arguments);
    MT_RUN(integration_checkout_pay_and_ship);
    MT_RUN(integration_reservation_rolls_back);
    MT_RUN(integration_pricing_failure_does_not_reserve);
    MT_RUN(integration_snapshot_and_cancel);
    MT_RUN(integration_cancel_rolls_back_on_restock_failure);
    return MT_RESULT();
}
