#include "minitest.h"

#include <limits.h>

#include "unishop/cart.h"

static void test_add_duplicate(void) {
    us_cart_t cart;
    us_product_t first = {.sku = "A", .price_cents = 4};
    us_product_t second = {.sku = "A", .price_cents = 6};
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &first, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &second, 2));
    MT_ASSERT_INT_EQ(1, cart.count);
    MT_ASSERT_INT_EQ(3, cart.lines[0].quantity);
    MT_ASSERT_TRUE(cart.lines[0].product == &first);
}

static void test_cart_capacity(void) {
    us_cart_t cart;
    us_product_t products[US_CART_MAX + 1] = {0};
    us_cart_init(&cart);
    for (size_t i = 0; i < US_CART_MAX + 1; ++i) {
        products[i].sku[0] = (char)('A' + i);
    }
    for (size_t i = 0; i < US_CART_MAX; ++i) {
        MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &products[i], 1));
    }
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_cart_add(&cart, &products[US_CART_MAX], 1));
    MT_ASSERT_INT_EQ(US_CART_MAX, cart.count);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &products[0], 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, products[0].sku));
    MT_ASSERT_TRUE(cart.lines[0].product == &products[1]);
    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, products[US_CART_MAX - 1].sku));
    MT_ASSERT_INT_EQ(US_CART_MAX - 2, cart.count);
}

static void test_remove_idempotent(void) {
    us_cart_t cart = {0};
    us_product_t product = {.sku = "A"};
    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, "A"));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, " a "));
    MT_ASSERT_INT_EQ(0, cart.count);
    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, "A"));
}

static void test_quantity_overflow(void) {
    us_cart_t cart = {0};
    us_product_t product = {.sku = "A"};
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, INT_MAX));
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(INT_MAX, cart.lines[0].quantity);
}

static void check_subtotal(int64_t first_price, int quantity, int64_t second_price,
                           int expected_status, int64_t expected_sum) {
    us_cart_t cart = {0};
    us_product_t first = {.sku = "A", .price_cents = first_price};
    us_product_t second = {.sku = "B", .price_cents = second_price};
    int64_t subtotal = 17;
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &first, quantity));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &second, 1));
    MT_ASSERT_INT_EQ(expected_status, us_cart_subtotal_checked(&cart, &subtotal));
    MT_ASSERT_INT_EQ(expected_sum, subtotal);
    MT_ASSERT_INT_EQ(expected_status == US_OK ? expected_sum : expected_status,
                     us_cart_subtotal(&cart));
}

static void test_subtotal_cases(void) {
    static const struct {
        const char *label;
        int64_t first_price;
        int quantity;
        int64_t second_price;
        int status;
        int64_t expected;
    } cases[] = {
        {"int64 subtotal", INT64_C(4000000000), 2, 1, US_OK, INT64_C(8000000001)},
        {"zero quantity", INT64_MAX, 0, 0, US_OK, 0},
        {"exact maximum", INT64_MAX - 1, 1, 1, US_OK, INT64_MAX},
        {"multiply overflow", INT64_MAX, 2, 0, US_ERR_RANGE, 17},
        {"addition overflow", INT64_MAX, 1, 1, US_ERR_RANGE, 17},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        MT_RUN_NAMED(cases[i].label, check_subtotal(cases[i].first_price, cases[i].quantity,
                     cases[i].second_price, cases[i].status, cases[i].expected));
    }
}

static void test_cart_rejects_bad_arguments(void) {
    us_cart_t cart = {0};
    us_product_t product = {.sku = "A"};
    int64_t subtotal = 0;
    us_cart_init(NULL);
    us_cart_clear(NULL);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(NULL, &product, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(&cart, NULL, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(&cart, &product, -1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_remove(NULL, "A"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_remove(&cart, NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_remove(&cart, ""));
    MT_ASSERT_INT_EQ(0, us_cart_subtotal(NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_subtotal_checked(NULL, &subtotal));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_subtotal_checked(&cart, NULL));
}

static void test_cart_rejects_invalid_structure(void) {
    us_cart_t cart = {.count = US_CART_MAX + 1};
    us_product_t product = {.sku = "A"};
    int64_t subtotal = 7;
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_cart_remove(&cart, "A"));
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_cart_subtotal_checked(&cart, &subtotal));
    cart.count = 1;
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_remove(&cart, "A"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_subtotal_checked(&cart, &subtotal));
    MT_ASSERT_INT_EQ(7, subtotal);
    us_cart_clear(&cart);
    MT_ASSERT_INT_EQ(0, cart.count);
}

int main(void) {
    MT_RUN(test_add_duplicate);
    MT_RUN(test_cart_capacity);
    MT_RUN(test_remove_idempotent);
    MT_RUN(test_quantity_overflow);
    test_subtotal_cases();
    MT_RUN(test_cart_rejects_bad_arguments);
    MT_RUN(test_cart_rejects_invalid_structure);
    return MT_RESULT();
}
