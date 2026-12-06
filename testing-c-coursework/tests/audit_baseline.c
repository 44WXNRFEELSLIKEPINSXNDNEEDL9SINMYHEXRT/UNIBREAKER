/* Portable functional checks shared by the original and corrected versions. */
#include "minitest.h"

#include "unishop/order.h"

static void test_sku_normalization(void) {
    us_product_t product;
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, " book ", "Book", 1, 1));
    MT_ASSERT_STR_EQ("BOOK", product.sku);
}

static void test_exact_stock_reservation(void) {
    us_product_t product = {.stock = 1};
    MT_ASSERT_INT_EQ(US_OK, us_product_reserve(&product, 1));
    MT_ASSERT_INT_EQ(0, product.stock);
}

static void test_cart_duplicate_is_added(void) {
    us_cart_t cart = {0};
    us_product_t product = {.sku = "BOOK", .stock = 4};
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 2));
    MT_ASSERT_INT_EQ(3, cart.lines[0].quantity);
}

static void test_absent_removal_is_successful(void) {
    us_cart_t cart = {0};
    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, "BOOK"));
    MT_ASSERT_INT_EQ(0, cart.count);
}

static void test_coupon_threshold(void) {
    us_cart_t cart = {0};
    us_product_t product = {.sku = "BOOK", .price_cents = 10000};
    us_price_t price;
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_calculate_total(&cart, "SAVE10", 0, 0, &price));
    MT_ASSERT_INT_EQ(9000, price.total);
}

static void test_shipping_threshold(void) {
    us_cart_t cart = {0};
    us_product_t product = {.sku = "BOOK", .price_cents = 5000};
    us_price_t price;
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_calculate_total(&cart, NULL, 0, 0, &price));
    MT_ASSERT_INT_EQ(5000, price.total);
}

static void test_half_up_tax(void) {
    us_cart_t cart = {0};
    us_product_t product = {.sku = "BOOK", .price_cents = 1};
    us_price_t price;
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_calculate_total(&cart, NULL, 0, 5000, &price));
    MT_ASSERT_INT_EQ(1, price.tax);
}

static void test_failed_checkout_does_not_change_stock(void) {
    us_cart_t cart = {0};
    us_order_t order = {0};
    us_product_t first = {.sku = "A", .stock = 4};
    us_product_t second = {.sku = "B", .stock = 1};
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &first, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &second, 2));
    MT_ASSERT_INT_EQ(US_ERR_STOCK, us_order_create(&order, 1, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(4, first.stock);
    MT_ASSERT_INT_EQ(1, second.stock);
}

int main(void) {
    MT_RUN(test_sku_normalization);
    MT_RUN(test_exact_stock_reservation);
    MT_RUN(test_cart_duplicate_is_added);
    MT_RUN(test_absent_removal_is_successful);
    MT_RUN(test_coupon_threshold);
    MT_RUN(test_shipping_threshold);
    MT_RUN(test_half_up_tax);
    MT_RUN(test_failed_checkout_does_not_change_stock);
    return MT_RESULT();
}
