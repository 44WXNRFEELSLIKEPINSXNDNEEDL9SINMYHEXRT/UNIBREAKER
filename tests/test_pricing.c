#include "minitest.h"

#include "unishop/pricing.h"

typedef struct {
    const char *label;
    int64_t subtotal;
    const char *coupon;
    int vip;
    int basis_points;
    int status;
    int64_t discount;
    int64_t tax;
    int64_t shipping;
    int64_t total;
} price_case_t;

static void check_price(const price_case_t *row) {
    us_cart_t cart = {0};
    us_product_t product = {.sku = "A", .price_cents = row->subtotal};
    us_price_t price = {.total = -123};
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(row->status, us_calculate_total(&cart, row->coupon, row->vip,
                     row->basis_points, &price));
    MT_ASSERT_INT_EQ(row->total, price.total);
    if (row->status == US_OK) {
        MT_ASSERT_INT_EQ(row->subtotal, price.subtotal);
        MT_ASSERT_INT_EQ(row->discount, price.discount);
        MT_ASSERT_INT_EQ(row->tax, price.tax);
        MT_ASSERT_INT_EQ(row->shipping, price.shipping);
    }
}

static void test_coupon_cases(void) {
    static const price_case_t cases[] = {
        {"below SAVE10",   9999, "SAVE10", 0,    0, US_OK,    0,   0,   0, 9999},
        {"at SAVE10",     10000, "SAVE10", 0,    0, US_OK, 1000,   0,   0, 9000},
        {"SAVE10 half-up",10005, "SAVE10", 0,    0, US_OK, 1001,   0,   0, 9004},
        {"FIXED5 clamp",    200,"FIXED5",  0, 2000, US_OK,  200,   0, 499,  499},
        {"FIXED5 with VIP",5400,"FIXED5",  1, 2000, US_OK,  745, 931, 499, 6085},
        {"unknown coupon", 5500,"OTHER",   0,    0, US_OK,    0,   0,   0, 5500},
        {"VIP half-up",    5009, NULL,     1,    0, US_OK,  250,   0, 499, 5258},
        {"VIP exact half", 5010, NULL,     1,    0, US_OK,  251,   0, 499, 5258},
        {"nonzero VIP",    5010, NULL,     2,    0, US_OK,  251,   0, 499, 5258},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        MT_RUN_NAMED(cases[i].label, check_price(&cases[i]));
    }
}

static void test_tax_shipping_cases(void) {
    static const price_case_t cases[] = {
        {"below free shipping",   4999, NULL, 0,     0, US_OK,           0,  0, 499, 5498},
        {"at free shipping",      5000, NULL, 0,     0, US_OK,           0,  0,   0, 5000},
        {"half-cent tax",            1, NULL, 0,  5000, US_OK,           0,  1, 499,  501},
        {"below half-cent tax",      1, NULL, 0,  4999, US_OK,           0,  0, 499,  500},
        {"tax maximum",             10, NULL, 0, 10000, US_OK,           0, 10, 499,  519},
        {"negative tax",            10, NULL, 0,    -1, US_ERR_ARGUMENT, 0,  0,   0, -123},
        {"tax above maximum",       10, NULL, 0, 10001, US_ERR_ARGUMENT, 0,  0,   0, -123},
        {"exact maximum",    INT64_MAX, NULL, 0,     0, US_OK,           0,  0,   0, INT64_MAX},
        {"total overflow",   INT64_MAX, NULL, 0, 10000, US_ERR_RANGE,   0,  0,   0, -123},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        MT_RUN_NAMED(cases[i].label, check_price(&cases[i]));
    }
}

static void test_pricing_arguments(void) {
    us_price_t price = {0};
    us_cart_t cart = {0};
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_calculate_total(NULL, NULL, 0, 0, &price));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_calculate_total(&cart, NULL, 0, 0, NULL));
}

static void test_subtotal_failure_propagates(void) {
    us_cart_t cart = {0};
    us_product_t product = {.sku = "A", .price_cents = INT64_MAX};
    us_price_t price = {.subtotal = 1, .discount = 2, .tax = 3, .shipping = 4, .total = 5};
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 2));
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_calculate_total(&cart, NULL, 0, 0, &price));
    MT_ASSERT_INT_EQ(1, price.subtotal);
    MT_ASSERT_INT_EQ(2, price.discount);
    MT_ASSERT_INT_EQ(3, price.tax);
    MT_ASSERT_INT_EQ(4, price.shipping);
    MT_ASSERT_INT_EQ(5, price.total);
}

int main(void) {
    test_coupon_cases();
    test_tax_shipping_cases();
    MT_RUN(test_pricing_arguments);
    MT_RUN(test_subtotal_failure_propagates);
    return MT_RESULT();
}
