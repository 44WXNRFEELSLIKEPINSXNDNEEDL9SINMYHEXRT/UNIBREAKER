#define _POSIX_C_SOURCE 200809L

#include "minitest.h"

#include <limits.h>
#include <stdlib.h>
#include <unistd.h>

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

static char storage_path[] = "/tmp/unishop-storage-XXXXXX";

static void integration_storage_round_trip(void) {
    us_repository_t repo = {0};
    us_product_t a;
    us_product_t b;
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&a, " a ", "Item, one", INT64_MAX, INT_MAX));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&b, "B", "", 0, 0));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &a));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &b));
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, storage_path));
    FILE *file = fopen(storage_path, "rb");
    MT_ASSERT_TRUE(file != NULL);
    uint8_t header[10];
    const size_t read = fread(header, 1, sizeof(header), file);
    fclose(file);
    MT_ASSERT_INT_EQ(sizeof(header), read);
    const uint8_t expected[] = {'U', 'S', 'H', 'P', 0, 1, 0, 2, 0, 24};
    MT_ASSERT_TRUE(memcmp(header, expected, sizeof(expected)) == 0);

    us_repository_t loaded = {.count = 1};
    MT_ASSERT_INT_EQ(US_OK, us_repository_load(&loaded, storage_path));
    MT_ASSERT_INT_EQ(2, loaded.count);
    MT_ASSERT_STR_EQ("A", loaded.products[0].sku);
    MT_ASSERT_STR_EQ("Item, one", loaded.products[0].name);
    MT_ASSERT_INT_EQ(INT64_MAX, loaded.products[0].price_cents);
    MT_ASSERT_INT_EQ(INT_MAX, loaded.products[0].stock);
    MT_ASSERT_STR_EQ("", loaded.products[1].name);
    MT_ASSERT_INT_EQ(0, loaded.products[1].price_cents);
    MT_ASSERT_INT_EQ(0, loaded.products[1].stock);
    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, storage_path));
    MT_ASSERT_INT_EQ(US_OK, us_repository_load(&loaded, storage_path));
    MT_ASSERT_INT_EQ(0, loaded.count);
}

static void check_bad_storage(size_t offset, int byte, size_t length) {
    unsigned char binary[] = {
        'U', 'S', 'H', 'P', 0, 1, 0, 1, 0, 16, 1, 1,
        0, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0, 1, 'A', 'n', 0,
    };
    if (offset < sizeof(binary)) {
        binary[offset] = (unsigned char)byte;
    }
    FILE *file = fopen(storage_path, "wb");
    MT_ASSERT_TRUE(file != NULL);
    const size_t written = fwrite(binary, 1, length, file);
    const int closed = fclose(file);
    MT_ASSERT_INT_EQ(length, written);
    MT_ASSERT_INT_EQ(0, closed);
    us_repository_t repo = {.count = 1, .products = {{.sku = "OLD", .stock = 4}}};
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, storage_path));
    MT_ASSERT_INT_EQ(1, repo.count);
    MT_ASSERT_STR_EQ("OLD", repo.products[0].sku);
    MT_ASSERT_INT_EQ(4, repo.products[0].stock);
}

static void test_invalid_binary_cases(void) {
    static const struct {
        const char *label;
        size_t offset;
        int byte;
        size_t length;
    } cases[] = {
        {"invalid magic", 0, 'X', 26},
        {"unknown version", 5, 2, 26},
        {"out of range count", 7, US_PRODUCTS_MAX + 1, 26},
        {"short header", 27, 0, 7},
        {"short length field", 27, 0, 9},
        {"short record", 27, 0, 25},
        {"length underflow", 9, 13, 26},
        {"length overflow", 9, 255, 26},
        {"empty SKU", 10, 0, 26},
        {"oversize SKU", 10, US_SKU_MAX, 26},
        {"oversize name", 11, US_NAME_MAX, 26},
        {"length disagrees", 11, 0, 26},
        {"embedded null", 25, 0, 26},
        {"price out of range", 12, 128, 26},
        {"stock out of range", 20, 128, 26},
        {"noncanonical SKU", 24, 'a', 26},
        {"trailing byte", 27, 0, 27},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        MT_RUN_NAMED(cases[i].label, check_bad_storage(cases[i].offset, cases[i].byte,
                     cases[i].length));
    }
}

static void integration_storage_rejects_duplicate_records(void) {
    static const unsigned char header[] = {'U', 'S', 'H', 'P', 0, 1, 0, 2};
    static const unsigned char record[] = {0, 15, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 'A'};
    FILE *file = fopen(storage_path, "wb");
    MT_ASSERT_TRUE(file != NULL);
    const size_t headers = fwrite(header, sizeof(header), 1, file);
    const size_t first = fwrite(record, sizeof(record), 1, file);
    const size_t second = fwrite(record, sizeof(record), 1, file);
    const int closed = fclose(file);
    MT_ASSERT_INT_EQ(1, headers);
    MT_ASSERT_INT_EQ(1, first);
    MT_ASSERT_INT_EQ(1, second);
    MT_ASSERT_INT_EQ(0, closed);
    us_repository_t repo = {.count = 1, .products = {{.sku = "OLD"}}};
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, storage_path));
    MT_ASSERT_INT_EQ(1, repo.count);
    MT_ASSERT_STR_EQ("OLD", repo.products[0].sku);
}

static void integration_failed_save_preserves_previous_file(void) {
    us_repository_t repo = {.count = 1, .products = {{.sku = "OLD"}}};
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, storage_path));
    repo.products[0].sku[0] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_save(&repo, storage_path));
    repo.count = 2;
    repo.products[0] = (us_product_t){.sku = "NEW"};
    repo.products[1] = repo.products[0];
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_save(&repo, storage_path));
    MT_ASSERT_INT_EQ(US_OK, us_repository_load(&repo, storage_path));
    MT_ASSERT_INT_EQ(1, repo.count);
    MT_ASSERT_STR_EQ("OLD", repo.products[0].sku);
}

static void test_storage_io_errors(void) {
    us_repository_t repo = {.count = 1, .products = {{.sku = "OLD"}}};
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_save(NULL, storage_path));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_save(&repo, NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_load(NULL, storage_path));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_load(&repo, NULL));
    MT_ASSERT_INT_EQ(US_ERR_IO, us_repository_save(&repo, ""));
    MT_ASSERT_INT_EQ(US_ERR_IO, us_repository_load(&repo, ""));
    MT_ASSERT_INT_EQ(US_ERR_IO, us_repository_load(&repo, "/tmp"));
    MT_ASSERT_INT_EQ(1, repo.count);
    MT_ASSERT_STR_EQ("OLD", repo.products[0].sku);
    repo.count = US_PRODUCTS_MAX + 1;
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_repository_save(&repo, storage_path));
}

int main(void) {
    const int storage_fd = mkstemp(storage_path);
    if (storage_fd < 0) {
        perror("mkstemp");
        return 1;
    }
    close(storage_fd);
    MT_RUN(test_repository_capacity_and_replacement);
    test_search_cases();
    MT_RUN(test_repository_arguments);
    MT_RUN(test_repository_invalid_products);
    MT_RUN(integration_storage_round_trip);
    test_invalid_binary_cases();
    MT_RUN(integration_storage_rejects_duplicate_records);
    MT_RUN(integration_failed_save_preserves_previous_file);
    MT_RUN(test_storage_io_errors);
    unlink(storage_path);
    return MT_RESULT();
}
