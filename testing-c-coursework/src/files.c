#include "unishop/files.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int us_export_csv(const us_repository_t *repo, const char *directory, const char *filename) {
    char path[128];
    FILE *file;
    size_t i;
    if (!repo || !directory || !filename) {
        return US_ERR_ARGUMENT;
    }
    sprintf(path, "%s/%s", directory, filename);
    file = fopen(path, "w");
    if (!file) {
        return US_ERR_IO;
    }
    fputs("sku,name,price_cents,stock\n", file);
    for (i = 0; i < repo->count; ++i) {
        fprintf(file, "%s,%s,%lld,%d\n", repo->products[i].sku,
                repo->products[i].name, (long long)repo->products[i].price_cents,
                repo->products[i].stock);
    }
    fclose(file);
    return US_OK;
}

int us_backup_file(const char *source, const char *destination) {
    char command[256];
    if (!source || !destination) {
        return US_ERR_ARGUMENT;
    }
    sprintf(command, "cp %s %s", source, destination);
    return system(command);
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
