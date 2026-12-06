#include "unishop/storage.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "internal.h"

void us_repository_init(us_repository_t *repo) {
    if (repo) {
        repo->count = 0;
    }
}

int us_repository_put(us_repository_t *repo, const us_product_t *product) {
    us_product_t *existing;
    if (!repo || !us_product_is_valid(product)) {
        return US_ERR_ARGUMENT;
    }
    if (repo->count > US_PRODUCTS_MAX) {
        return US_ERR_RANGE;
    }
    existing = us_repository_find(repo, product->sku);
    if (existing) {
        *existing = *product;
        return US_OK;
    }
    if (repo->count == US_PRODUCTS_MAX) {
        return US_ERR_RANGE;
    }
    repo->products[repo->count++] = *product;
    return US_OK;
}

us_product_t *us_repository_find(us_repository_t *repo, const char *sku) {
    size_t i;
    if (!repo || !sku || repo->count > US_PRODUCTS_MAX) {
        return NULL;
    }
    char normalized[US_SKU_MAX];
    if (us_normalize_sku(sku, normalized) != US_OK) {
        return NULL;
    }
    for (i = 0; i < repo->count; ++i) {
        if (memcmp(repo->products[i].sku, normalized, strlen(normalized) + 1) == 0) {
            return &repo->products[i];
        }
    }
    return NULL;
}

size_t us_repository_search(const us_repository_t *repo, const char *text,
                            us_product_t *results, size_t capacity) {
    size_t i;
    size_t found = 0;
    if (!repo || !text || !results || repo->count > US_PRODUCTS_MAX) {
        return 0;
    }
    for (i = 0; i < repo->count && found < capacity; ++i) {
        if (memchr(repo->products[i].name, '\0', US_NAME_MAX) &&
            strstr(repo->products[i].name, text)) {
            results[found++] = repo->products[i];
        }
    }
    return found;
}

enum { HEADER_SIZE = 8, RECORD_FIELDS_SIZE = 14 };
static const uint8_t format_signature[] = {'U', 'S', 'H', 'P', 0, 1};

static void encode_be(uint8_t *bytes, size_t size, uint64_t value) {
    while (size > 0) {
        bytes[--size] = (uint8_t)(value & UINT64_C(0xff));
        value >>= 8;
    }
}

static uint64_t decode_be(const uint8_t *bytes, size_t size) {
    uint64_t value = 0;
    for (size_t i = 0; i < size; ++i) {
        value = (value << 8) | bytes[i];
    }
    return value;
}

static int write_repository(FILE *file, const void *context) {
    const us_repository_t *repo = context;
    uint8_t header[HEADER_SIZE];
    memcpy(header, format_signature, sizeof(format_signature));
    encode_be(header + sizeof(format_signature), 2, repo->count);
    if (fwrite(header, 1, sizeof(header), file) != sizeof(header)) {
        return US_ERR_IO;
    }
    for (size_t i = 0; i < repo->count; ++i) {
        const us_product_t *product = &repo->products[i];
        if (!us_product_is_valid(product)) {
            return US_ERR_ARGUMENT;
        }
        for (size_t j = 0; j < i; ++j) {
            if (strcmp(product->sku, repo->products[j].sku) == 0) {
                return US_ERR_ARGUMENT;
            }
        }
        const size_t sku_length = strlen(product->sku);
        const size_t name_length = strlen(product->name);
        const size_t length = RECORD_FIELDS_SIZE + sku_length + name_length;
        uint8_t bytes[2 + RECORD_FIELDS_SIZE + US_SKU_MAX + US_NAME_MAX];
        encode_be(bytes, 2, length);
        bytes[2] = (uint8_t)sku_length;
        bytes[3] = (uint8_t)name_length;
        encode_be(bytes + 4, 8, (uint64_t)product->price_cents);
        encode_be(bytes + 12, 4, (uint64_t)product->stock);
        memcpy(bytes + 2 + RECORD_FIELDS_SIZE, product->sku, sku_length);
        memcpy(bytes + 2 + RECORD_FIELDS_SIZE + sku_length, product->name, name_length);
        if (fwrite(bytes, 1, length + 2, file) != length + 2) {
            return US_ERR_IO;
        }
    }
    return US_OK;
}

static int read_product(FILE *file, us_product_t *product) {
    uint8_t size_bytes[2];
    uint8_t bytes[RECORD_FIELDS_SIZE + US_SKU_MAX - 1 + US_NAME_MAX - 1];
    if (fread(size_bytes, 1, sizeof(size_bytes), file) != sizeof(size_bytes)) {
        return US_ERR_FORMAT;
    }
    const size_t length = (size_t)decode_be(size_bytes, 2);
    if (length < RECORD_FIELDS_SIZE || length > sizeof(bytes) ||
        fread(bytes, 1, length, file) != length) {
        return US_ERR_FORMAT;
    }
    const size_t sku_length = bytes[0];
    const size_t name_length = bytes[1];
    if (sku_length == 0 || sku_length >= US_SKU_MAX || name_length >= US_NAME_MAX ||
        length != RECORD_FIELDS_SIZE + sku_length + name_length ||
        memchr(bytes + RECORD_FIELDS_SIZE, '\0', sku_length + name_length)) {
        return US_ERR_FORMAT;
    }
    const uint64_t price = decode_be(bytes + 2, 8);
    const uint64_t stock = decode_be(bytes + 10, 4);
    if (price > INT64_MAX || stock > INT_MAX) {
        return US_ERR_FORMAT;
    }
    *product = (us_product_t){.price_cents = (int64_t)price, .stock = (int)stock};
    memcpy(product->sku, bytes + RECORD_FIELDS_SIZE, sku_length);
    memcpy(product->name, bytes + RECORD_FIELDS_SIZE + sku_length, name_length);
    return us_product_is_valid(product) ? US_OK : US_ERR_FORMAT;
}

static int read_repository(FILE *file, us_repository_t *repo) {
    uint8_t header[HEADER_SIZE];
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, format_signature, sizeof(format_signature)) != 0) {
        return US_ERR_FORMAT;
    }
    const size_t count = (size_t)decode_be(header + sizeof(format_signature), 2);
    if (count > US_PRODUCTS_MAX) {
        return US_ERR_FORMAT;
    }
    while (repo->count < count) {
        us_product_t product;
        if (read_product(file, &product) != US_OK || us_repository_find(repo, product.sku)) {
            return US_ERR_FORMAT;
        }
        repo->products[repo->count++] = product;
    }
    return fgetc(file) == EOF ? US_OK : US_ERR_FORMAT;
}

int us_repository_save(const us_repository_t *repo, const char *path) {
    if (!repo || !path) {
        return US_ERR_ARGUMENT;
    }
    if (repo->count > US_PRODUCTS_MAX) {
        return US_ERR_RANGE;
    }
    return us_write_atomic(path, write_repository, repo);
}

int us_repository_load(us_repository_t *repo, const char *path) {
    if (!repo || !path) {
        return US_ERR_ARGUMENT;
    }
    FILE *file = fopen(path, "rb");
    if (!file) {
        return US_ERR_IO;
    }
    us_repository_t loaded = {0};
    int status = read_repository(file, &loaded);
    if (ferror(file)) {
        status = US_ERR_IO;
    }
    if (fclose(file) != 0) {
        status = US_ERR_IO;
    }
    if (status == US_OK) {
        *repo = loaded;
    }
    return status;
}
