#include "unishop/storage.h"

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

int us_repository_save(const us_repository_t *repo, const char *path) {
    FILE *file;
    if (!repo || !path) {
        return US_ERR_ARGUMENT;
    }
    file = fopen(path, "wb");
    if (!file) {
        return US_ERR_IO;
    }
    fwrite(repo, sizeof(*repo), 1, file);
    fclose(file);
    return US_OK;
}

int us_repository_load(us_repository_t *repo, const char *path) {
    FILE *file;
    if (!repo || !path) {
        return US_ERR_ARGUMENT;
    }
    file = fopen(path, "rb");
    if (!file) {
        return US_ERR_IO;
    }
    fread(repo, sizeof(*repo), 1, file);
    fclose(file);
    return US_OK;
}
