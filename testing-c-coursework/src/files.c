#include "unishop/files.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "internal.h"

static bool spreadsheet_formula(const char *text) {
    const unsigned char *first = (const unsigned char *)text;
    while (*first != '\0' && *first <= ' ') {
        ++first;
    }
    return *first != '\0' && strchr("=+-@", *first) != NULL;
}

static bool write_csv_field(FILE *file, const char *text) {
    if (fputc('"', file) == EOF || (spreadsheet_formula(text) && fputc('\'', file) == EOF)) {
        return false;
    }
    for (const unsigned char *byte = (const unsigned char *)text; *byte; ++byte) {
        if ((*byte == '"' && fputc('"', file) == EOF) || fputc(*byte, file) == EOF) {
            return false;
        }
    }
    return fputc('"', file) != EOF;
}

static int write_csv(FILE *file, const void *context) {
    const us_repository_t *repo = context;
    if (fputs("sku,name,price_cents,stock\r\n", file) == EOF) {
        return US_ERR_IO;
    }
    for (size_t i = 0; i < repo->count; ++i) {
        const us_product_t *product = &repo->products[i];
        if (!us_product_is_valid(product)) {
            return US_ERR_ARGUMENT;
        }
        if (!write_csv_field(file, product->sku) || fputc(',', file) == EOF ||
            !write_csv_field(file, product->name) ||
            fprintf(file, ",%" PRId64 ",%d\r\n", product->price_cents, product->stock) < 0) {
            return US_ERR_IO;
        }
    }
    return US_OK;
}

int us_export_csv(const us_repository_t *repo, const char *directory, const char *filename) {
    if (!repo || !directory || !filename || !*directory || !*filename ||
        strcmp(filename, ".") == 0 || strcmp(filename, "..") == 0 ||
        strpbrk(filename, "/\\") != NULL) {
        return US_ERR_ARGUMENT;
    }
    if (repo->count > US_PRODUCTS_MAX) {
        return US_ERR_RANGE;
    }
    const size_t directory_length = strlen(directory);
    const size_t filename_length = strlen(filename);
    if (filename_length > SIZE_MAX - 2 || directory_length > SIZE_MAX - filename_length - 2) {
        return US_ERR_RANGE;
    }
    char *path = malloc(directory_length + filename_length + 2);
    if (!path) {
        return US_ERR_MEMORY;
    }
    memcpy(path, directory, directory_length);
    path[directory_length] = '/';
    memcpy(path + directory_length + 1, filename, filename_length + 1);
    const int status = us_write_atomic(path, write_csv, repo);
    free(path);
    return status;
}

static int copy_data(FILE *destination, const void *context) {
    const char *path = context;
    FILE *source = fopen(path, "rb");
    if (!source) {
        return US_ERR_IO;
    }
    unsigned char buffer[8192];
    int status = US_OK;
    size_t size;
    while ((size = fread(buffer, 1, sizeof(buffer), source)) > 0) {
        if (fwrite(buffer, 1, size, destination) != size) {
            status = US_ERR_IO;
            break;
        }
    }
    if (ferror(source)) {
        status = US_ERR_IO;
    }
    if (fclose(source) != 0) {
        status = US_ERR_IO;
    }
    return status;
}

int us_backup_file(const char *source, const char *destination) {
    if (!source || !destination) {
        return US_ERR_ARGUMENT;
    }
    return us_write_atomic(destination, copy_data, source);
}

static int parse_decimal(const uint8_t *data, size_t size, uint64_t limit, uint64_t *number) {
    if (size == 0) {
        return US_ERR_FORMAT;
    }
    uint64_t value = 0;
    for (size_t i = 0; i < size; ++i) {
        if (data[i] < '0' || data[i] > '9') {
            return US_ERR_FORMAT;
        }
        const unsigned digit = (unsigned)(data[i] - '0');
        if (value > (limit - digit) / 10) {
            return US_ERR_RANGE;
        }
        value = value * 10 + digit;
    }
    *number = value;
    return US_OK;
}

int us_parse_product_line(const uint8_t *data, size_t size, us_product_t *product) {
    if (!data || !product) {
        return US_ERR_ARGUMENT;
    }
    if (size > US_PRODUCT_LINE_MAX) {
        return US_ERR_RANGE;
    }
    if (size > 0 && data[size - 1] == '\n') {
        --size;
        if (size > 0 && data[size - 1] == '\r') {
            --size;
        }
    }
    size_t starts[4] = {0};
    size_t lengths[4] = {0};
    size_t field = 0;
    for (size_t i = 0; i < size; ++i) {
        const uint8_t byte = data[i];
        if (byte == '\0' || byte == '\r' || byte == '\n') {
            return US_ERR_FORMAT;
        }
        if (byte == ',') {
            if (field == 3) {
                return US_ERR_FORMAT;
            }
            starts[++field] = i + 1;
        } else {
            lengths[field]++;
        }
    }
    if (field != 3) {
        return US_ERR_FORMAT;
    }
    if (lengths[1] >= US_NAME_MAX) {
        return US_ERR_RANGE;
    }
    uint64_t price;
    uint64_t stock;
    int status = parse_decimal(data + starts[2], lengths[2], INT64_MAX, &price);
    if (status != US_OK) {
        return status;
    }
    status = parse_decimal(data + starts[3], lengths[3], INT_MAX, &stock);
    if (status != US_OK) {
        return status;
    }
    char sku[US_PRODUCT_LINE_MAX + 1];
    char name[US_NAME_MAX];
    memcpy(sku, data + starts[0], lengths[0]);
    sku[lengths[0]] = '\0';
    memcpy(name, data + starts[1], lengths[1]);
    name[lengths[1]] = '\0';
    return us_product_init(product, sku, name, (int64_t)price, (int)stock);
}
