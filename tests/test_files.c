#define _POSIX_C_SOURCE 200809L

#include "minitest.h"

#include <stdlib.h>
#include <unistd.h>

#include "unishop/files.h"

static char directory[] = "/tmp/unishop-files-XXXXXX";

static void check_file(const char *path, const unsigned char *expected, size_t length) {
    FILE *file = fopen(path, "rb");
    MT_ASSERT_TRUE(file != NULL);
    for (size_t i = 0; i < length; ++i) {
        int byte = fgetc(file);
        if (byte != expected[i]) {
            fclose(file);
            MT_ASSERT_INT_EQ(expected[i], byte);
        }
    }
    const int end = fgetc(file);
    const int error = ferror(file);
    fclose(file);
    MT_ASSERT_INT_EQ(EOF, end);
    MT_ASSERT_INT_EQ(0, error);
}

static void integration_import_repository_and_csv(void) {
    static const char line[] = " part ,Book,4999,4";
    us_product_t product;
    us_repository_t repo = {0};
    char path[128];
    snprintf(path, sizeof(path), "%s/catalog.csv", directory);
    MT_ASSERT_INT_EQ(US_OK, us_parse_product_line((const uint8_t *)line, strlen(line), &product));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_export_csv(&repo, directory, "catalog.csv"));
    static const unsigned char expected[] = "sku,name,price_cents,stock\r\n"
                                            "\"PART\",\"Book\",4999,4\r\n";
    check_file(path, expected, sizeof(expected) - 1);
    unlink(path);
}

static void test_csv_escaping(void) {
    us_repository_t repo = {
        .count = 6,
        .products = {
            {.sku = "A,1", .name = "A \"quoted\"\nname", .price_cents = INT64_MAX, .stock = 1},
            {.sku = "=PART", .name = "\t=example"},
            {.sku = "B", .name = "+example"},
            {.sku = "C", .name = "-example"},
            {.sku = "D", .name = " @example"},
            {.sku = "E", .name = ""},
        },
    };
    char path[128];
    snprintf(path, sizeof(path), "%s/escaped.csv", directory);
    MT_ASSERT_INT_EQ(US_OK, us_export_csv(&repo, directory, "escaped.csv"));
    static const unsigned char expected[] =
        "sku,name,price_cents,stock\r\n"
        "\"A,1\",\"A \"\"quoted\"\"\nname\",9223372036854775807,1\r\n"
        "\"'=PART\",\"'\t=example\",0,0\r\n"
        "\"B\",\"'+example\",0,0\r\n"
        "\"C\",\"'-example\",0,0\r\n"
        "\"D\",\"' @example\",0,0\r\n"
        "\"E\",\"\",0,0\r\n";
    check_file(path, expected, sizeof(expected) - 1);
    unlink(path);
}

static void check_filename(const char *name) {
    us_repository_t repo = {0};
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, name));
}

static void test_filename_cases(void) {
    static const struct {
        const char *label;
        const char *name;
    } cases[] = {
        {"empty filename", ""},
        {"self directory entry", "."},
        {"parent directory entry", ".."},
        {"multiple components", "nested/catalog.csv"},
        {"backslash separator", "nested\\catalog.csv"},
        {"absolute filename", "/catalog.csv"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        MT_RUN_NAMED(cases[i].label, check_filename(cases[i].name));
    }
}

static void test_export_does_not_follow_destination_symlink(void) {
    char target[128];
    char path[128];
    snprintf(target, sizeof(target), "%s/document", directory);
    snprintf(path, sizeof(path), "%s/link.csv", directory);
    FILE *file = fopen(target, "wb");
    MT_ASSERT_TRUE(file != NULL);
    const int written = fputc('X', file);
    const int closed = fclose(file);
    MT_ASSERT_INT_EQ('X', written);
    MT_ASSERT_INT_EQ(0, closed);
    MT_ASSERT_INT_EQ(0, symlink(target, path));
    us_repository_t repo = {0};
    MT_ASSERT_INT_EQ(US_OK, us_export_csv(&repo, directory, "link.csv"));
    check_file(target, (const unsigned char *)"X", 1);
    static const unsigned char expected[] = "sku,name,price_cents,stock\r\n";
    check_file(path, expected, sizeof(expected) - 1);
    unlink(path);
    unlink(target);
}

static void test_export_io_failures(void) {
    char missing[128];
    snprintf(missing, sizeof(missing), "%s/missing", directory);
    us_repository_t repo = {0};
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(NULL, directory, "x"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, NULL, "x"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, "", "x"));
    MT_ASSERT_INT_EQ(US_ERR_IO, us_export_csv(&repo, missing, "x"));
    repo.count = US_PRODUCTS_MAX + 1;
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_export_csv(&repo, directory, "x"));
    repo.count = 1;
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, "x"));
}

static void integration_binary_backup(void) {
    char source[128];
    char destination[128];
    snprintf(source, sizeof(source), "%s/input copy.bin", directory);
    snprintf(destination, sizeof(destination), "%s/output copy.bin", directory);
    unsigned char data[8200];
    for (size_t i = 0; i < sizeof(data); ++i) {
        data[i] = (unsigned char)(i % 256);
    }
    FILE *file = fopen(source, "wb");
    MT_ASSERT_TRUE(file != NULL);
    const size_t written = fwrite(data, 1, sizeof(data), file);
    const int closed = fclose(file);
    MT_ASSERT_INT_EQ(sizeof(data), written);
    MT_ASSERT_INT_EQ(0, closed);
    MT_ASSERT_INT_EQ(US_OK, us_backup_file(source, destination));
    check_file(destination, data, sizeof(data));
    MT_ASSERT_INT_EQ(US_OK, us_backup_file(source, source));
    check_file(source, data, sizeof(data));
    unlink(source);
    unlink(destination);
}

static void integration_failed_backup_preserves_destination(void) {
    char source[128];
    char destination[128];
    snprintf(source, sizeof(source), "%s/absent", directory);
    snprintf(destination, sizeof(destination), "%s/target", directory);
    FILE *file = fopen(destination, "wb");
    MT_ASSERT_TRUE(file != NULL);
    const int written = fputc('X', file);
    const int closed = fclose(file);
    MT_ASSERT_INT_EQ('X', written);
    MT_ASSERT_INT_EQ(0, closed);
    MT_ASSERT_INT_EQ(US_ERR_IO, us_backup_file(source, destination));
    check_file(destination, (const unsigned char *)"X", 1);
    MT_ASSERT_INT_EQ(US_ERR_IO, us_backup_file(directory, destination));
    check_file(destination, (const unsigned char *)"X", 1);
    MT_ASSERT_INT_EQ(US_ERR_IO, us_backup_file(destination, directory));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_backup_file(NULL, destination));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_backup_file(destination, NULL));
    unlink(destination);
}

int main(void) {
    if (!mkdtemp(directory)) {
        perror("mkdtemp");
        return 1;
    }
    MT_RUN(integration_import_repository_and_csv);
    MT_RUN(test_csv_escaping);
    test_filename_cases();
    MT_RUN(test_export_does_not_follow_destination_symlink);
    MT_RUN(test_export_io_failures);
    MT_RUN(integration_binary_backup);
    MT_RUN(integration_failed_backup_preserves_destination);
    if (rmdir(directory) != 0) {
        perror("rmdir");
        return 1;
    }
    return MT_RESULT();
}
