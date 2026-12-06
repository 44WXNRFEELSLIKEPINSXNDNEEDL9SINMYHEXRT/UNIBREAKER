#include "minitest.h"

#include "unishop/storage.h"

static void test_repository_capacity_and_replacement(void) {
    us_repository_t repo;
    us_repository_init(&repo);
    for (size_t i = 0; i < US_PRODUCTS_MAX; ++i) {
        us_product_t product = {.name = "Item", .stock = 1};
        snprintf(product.sku, sizeof(product.sku), "P%zu", i);
        MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    }
    us_product_t spare = {.sku = "EXTRA", .stock = 1};
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_repository_put(&repo, &spare));
    MT_ASSERT_INT_EQ(US_PRODUCTS_MAX, repo.count);
    us_product_t update = {.sku = "P0", .name = "New name", .stock = 3};
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &update));
    MT_ASSERT_INT_EQ(US_PRODUCTS_MAX, repo.count);
    MT_ASSERT_TRUE(us_repository_find(&repo, " p0 ") == &repo.products[0]);
    MT_ASSERT_STR_EQ("New name", repo.products[0].name);
    MT_ASSERT_TRUE(us_repository_find(&repo, "NOT-FOUND") == NULL);
}

static void check_search(const char *text, size_t capacity, size_t found) {
    us_repository_t repo = {
        .products = {{.sku = "A", .name = "part one"}, {.sku = "B", .name = "part two"}},
        .count = 2,
    };
    us_product_t results[3] = {{.sku = "KEEP"}, {.sku = "KEEP"}, {.sku = "KEEP"}};
    MT_ASSERT_INT_EQ(found, us_repository_search(&repo, text, results, capacity));
    if (found >= 1) {
        MT_ASSERT_STR_EQ("A", results[0].sku);
    }
    if (found >= 2) {
        MT_ASSERT_STR_EQ("B", results[1].sku);
    }
    MT_ASSERT_STR_EQ("KEEP", results[found].sku);
}

static void test_search_cases(void) {
    static const struct {
        const char *label;
        const char *text;
        size_t capacity;
        size_t found;
    } cases[] = {
        {"zero search capacity", "part", 0, 0},
        {"one result slot", "part", 1, 1},
        {"exact search capacity", "part", 2, 2},
        {"search no match", "absent", 2, 0},
        {"search empty query", "", 2, 2},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        MT_RUN_NAMED(cases[i].label, check_search(cases[i].text, cases[i].capacity, cases[i].found));
    }
}

static void test_repository_arguments(void) {
    us_repository_t repo = {0};
    us_product_t product = {.sku = "A"};
    us_product_t result;
    us_repository_init(NULL);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(NULL, &product));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(&repo, NULL));
    MT_ASSERT_TRUE(us_repository_find(NULL, "a") == NULL);
    MT_ASSERT_TRUE(us_repository_find(&repo, NULL) == NULL);
    MT_ASSERT_TRUE(us_repository_find(&repo, "") == NULL);
    MT_ASSERT_INT_EQ(0, us_repository_search(NULL, "", &result, 1));
    MT_ASSERT_INT_EQ(0, us_repository_search(&repo, NULL, &result, 1));
    MT_ASSERT_INT_EQ(0, us_repository_search(&repo, "", NULL, 1));
    repo.count = US_PRODUCTS_MAX + 1;
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_repository_put(&repo, &product));
    MT_ASSERT_TRUE(us_repository_find(&repo, "a") == NULL);
    MT_ASSERT_INT_EQ(0, us_repository_search(&repo, "", &result, 1));
}

static void test_repository_invalid_products(void) {
    us_repository_t repo = {0};
    us_product_t no_sku = {.sku = ""};
    us_product_t lowercase = {.sku = "a"};
    us_product_t no_name_end = {.sku = "A"};
    us_product_t no_sku_end = {0};
    memset(no_name_end.name, 'n', sizeof(no_name_end.name));
    memset(no_sku_end.sku, 'a', sizeof(no_sku_end.sku));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(&repo, &no_sku));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(&repo, &lowercase));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(&repo, &no_name_end));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(&repo, &no_sku_end));
    repo.products[0] = no_name_end;
    repo.count = 1;
    us_product_t result;
    MT_ASSERT_INT_EQ(0, us_repository_search(&repo, "n", &result, 1));
}

int main(void) {
    MT_RUN(test_repository_capacity_and_replacement);
    test_search_cases();
    MT_RUN(test_repository_arguments);
    MT_RUN(test_repository_invalid_products);
    return MT_RESULT();
}
