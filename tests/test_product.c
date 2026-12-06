#include "minitest.h"

#include <limits.h>

#include "unishop/product.h"

static void check_sku(const char *input, int status, const char *expected) {
    us_product_t product = {.sku = "OLD", .stock = 3};
    MT_ASSERT_INT_EQ(status, us_product_init(&product, input, "item", 0, 0));
    MT_ASSERT_STR_EQ(expected, product.sku);
}

static void test_sku_cases(void) {
    static const struct {
        const char *label;
        const char *input;
        int status;
        const char *expected;
    } cases[] = {
        {"uppercase", "A-1", US_OK, "A-1"},
        {"trim and uppercase", " \tBa-2\r ", US_OK, "BA-2"},
        {"trim form feed", "\fA-1\f", US_OK, "A-1"},
        {"trim vertical tab", "\vA-1\v", US_OK, "A-1"},
        {"empty", "", US_ERR_ARGUMENT, "OLD"},
        {"whitespace", " \n\t", US_ERR_ARGUMENT, "OLD"},
        {"exact capacity", "abcdefghijklmno", US_OK, "ABCDEFGHIJKLMNO"},
        {"beyond capacity", "abcdefghijklmnop", US_ERR_RANGE, "OLD"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        MT_RUN_NAMED(cases[i].label, check_sku(cases[i].input, cases[i].status,
                                              cases[i].expected));
    }
}

static void test_name_boundary(void) {
    us_product_t product;
    char name[US_NAME_MAX + 1];
    memset(name, 'n', sizeof(name));
    name[US_NAME_MAX - 1] = '\0';
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", name, 1, 0));
    MT_ASSERT_INT_EQ(US_NAME_MAX - 1, strlen(product.name));
    name[US_NAME_MAX - 1] = 'n';
    name[US_NAME_MAX] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_product_init(&product, "B", name, 2, 1));
    MT_ASSERT_STR_EQ("A", product.sku);
}

static void test_product_arguments(void) {
    us_product_t product = {0};
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(NULL, "A", "A", 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, NULL, "A", 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, "A", NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, "A", "A", 0, -1));
}

static void test_negative_price(void) {
    us_product_t product = {.price_cents = 12};
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, "A", "", -1, 0));
    MT_ASSERT_INT_EQ(12, product.price_cents);
}

static void test_reserve_all_stock(void) {
    us_product_t product = {.stock = 2};
    MT_ASSERT_INT_EQ(US_ERR_STOCK, us_product_reserve(&product, 3));
    MT_ASSERT_INT_EQ(2, product.stock);
    MT_ASSERT_INT_EQ(US_OK, us_product_reserve(&product, 2));
    MT_ASSERT_INT_EQ(0, product.stock);
    MT_ASSERT_INT_EQ(US_OK, us_product_reserve(&product, 0));
}

static void test_release_bounds(void) {
    us_product_t product = {.stock = INT_MAX - 1};
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_release(&product, -1));
    MT_ASSERT_INT_EQ(US_OK, us_product_release(&product, 1));
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_product_release(&product, 1));
    MT_ASSERT_INT_EQ(INT_MAX, product.stock);
}

static void test_stock_arguments(void) {
    us_product_t product = {.stock = -1};
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_reserve(NULL, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_release(NULL, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_reserve(&product, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_release(&product, 0));
    product.stock = 0;
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_reserve(&product, -1));
}

int main(void) {
    test_sku_cases();
    MT_RUN(test_name_boundary);
    MT_RUN(test_product_arguments);
    MT_RUN(test_negative_price);
    MT_RUN(test_reserve_all_stock);
    MT_RUN(test_release_bounds);
    MT_RUN(test_stock_arguments);
    return MT_RESULT();
}
