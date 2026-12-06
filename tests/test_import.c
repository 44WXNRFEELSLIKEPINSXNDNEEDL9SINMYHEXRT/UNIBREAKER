#include "minitest.h"

#include <limits.h>

#include "unishop/files.h"

typedef struct {
    const char *label;
    const char *line;
    int status;
    const char *sku;
    const char *name;
    int64_t price;
    int stock;
} import_case_t;

static void check_import(const import_case_t *row) {
    us_product_t product = {.sku = "OLD", .name = "old", .price_cents = 4, .stock = 3};
    MT_ASSERT_INT_EQ(row->status, us_parse_product_line((const uint8_t *)row->line,
                     strlen(row->line), &product));
    if (row->status == US_OK) {
        MT_ASSERT_STR_EQ(row->sku, product.sku);
        MT_ASSERT_STR_EQ(row->name, product.name);
        MT_ASSERT_INT_EQ(row->price, product.price_cents);
        MT_ASSERT_INT_EQ(row->stock, product.stock);
    } else {
        MT_ASSERT_STR_EQ("OLD", product.sku);
        MT_ASSERT_STR_EQ("old", product.name);
        MT_ASSERT_INT_EQ(4, product.price_cents);
        MT_ASSERT_INT_EQ(3, product.stock);
    }
}

static void test_import_cases(void) {
    static const import_case_t cases[] = {
        {"simple import", "a,Name,100,2", US_OK, "A", "Name", 100, 2},
        {"trim and CRLF", " a ,Name,00,0\r\n", US_OK, "A", "Name", 0, 0},
        {"empty name", "A,,0,0\n", US_OK, "A", "", 0, 0},
        {"numeric maximum", "A,n,9223372036854775807,2147483647", US_OK, "A", "n", INT64_MAX, INT_MAX},
        {.label = "price out of range", .line = "A,n,9223372036854775808,0", .status = US_ERR_RANGE},
        {.label = "stock out of range", .line = "A,n,1,2147483648", .status = US_ERR_RANGE},
        {.label = "negative quantity", .line = "A,n,1,-1", .status = US_ERR_FORMAT},
        {.label = "negative price", .line = "A,n,-1,1", .status = US_ERR_FORMAT},
        {.label = "empty price", .line = "A,n,,1", .status = US_ERR_FORMAT},
        {.label = "empty stock", .line = "A,n,1,", .status = US_ERR_FORMAT},
        {.label = "wrong separator count", .line = "A,n,1", .status = US_ERR_FORMAT},
        {.label = "extra field", .line = "A,n,1,2,x", .status = US_ERR_FORMAT},
        {.label = "trailing junk", .line = "A,n,1,2x", .status = US_ERR_FORMAT},
        {.label = "embedded line break", .line = "A,n\n,1,2", .status = US_ERR_FORMAT},
        {.label = "empty SKU", .line = ",n,1,2", .status = US_ERR_ARGUMENT},
        {.label = "empty line", .line = "", .status = US_ERR_FORMAT},
        {.label = "bare newline", .line = "\n", .status = US_ERR_FORMAT},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        MT_RUN_NAMED(cases[i].label, check_import(&cases[i]));
    }
}

static void test_import_arguments_and_length(void) {
    us_product_t product = {.sku = "OLD"};
    uint8_t line[US_PRODUCT_LINE_MAX + 1];
    memset(line, ' ', sizeof(line));
    static const char end[] = "A,n,1,2";
    memcpy(line + US_PRODUCT_LINE_MAX - (sizeof(end) - 1), end, sizeof(end) - 1);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_parse_product_line(NULL, 0, &product));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_parse_product_line(line, 0, NULL));
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_parse_product_line(line, sizeof(line), &product));
    MT_ASSERT_STR_EQ("OLD", product.sku);
    MT_ASSERT_INT_EQ(US_OK, us_parse_product_line(line, US_PRODUCT_LINE_MAX, &product));
    MT_ASSERT_STR_EQ("A", product.sku);
}

static void test_import_requires_text_fields_within_bounds(void) {
    us_product_t product = {.sku = "OLD"};
    uint8_t line[2 + US_NAME_MAX + 4];
    memset(line, 'n', sizeof(line));
    memcpy(line, "A,", 2);
    memcpy(line + 2 + US_NAME_MAX, ",1,2", 4);
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_parse_product_line(line, sizeof(line), &product));
    line[3] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_parse_product_line(line, sizeof(line), &product));
    MT_ASSERT_STR_EQ("OLD", product.sku);
}

int main(void) {
    test_import_cases();
    MT_RUN(test_import_arguments_and_length);
    MT_RUN(test_import_requires_text_fields_within_bounds);
    return MT_RESULT();
}
