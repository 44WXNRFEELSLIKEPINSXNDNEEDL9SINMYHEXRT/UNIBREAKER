#include "unishop/product.h"

#include <limits.h>
#include <string.h>

#include "internal.h"

static bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

int us_normalize_sku(const char *input, char output[US_SKU_MAX]) {
    while (is_space(*input)) {
        ++input;
    }
    const char *end = input + strlen(input);
    while (end > input && is_space(end[-1])) {
        --end;
    }
    const size_t length = (size_t)(end - input);
    if (length == 0) {
        return US_ERR_ARGUMENT;
    }
    if (length >= US_SKU_MAX) {
        return US_ERR_RANGE;
    }
    for (size_t i = 0; i < length; ++i) {
        const char c = input[i];
        output[i] = c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
    }
    output[length] = '\0';
    return US_OK;
}

bool us_product_is_valid(const us_product_t *product) {
    char normalized[US_SKU_MAX];
    return product && product->price_cents >= 0 && product->stock >= 0 &&
           memchr(product->sku, '\0', sizeof(product->sku)) &&
           memchr(product->name, '\0', sizeof(product->name)) &&
           us_normalize_sku(product->sku, normalized) == US_OK &&
           strcmp(product->sku, normalized) == 0;
}

int us_product_init(us_product_t *product, const char *sku, const char *name,
                    int64_t price_cents, int stock) {
    if (!product || !sku || !name || stock < 0 || price_cents < 0) {
        return US_ERR_ARGUMENT;
    }
    us_product_t next = {.price_cents = price_cents, .stock = stock};
    int status = us_normalize_sku(sku, next.sku);
    if (status != US_OK) {
        return status;
    }
    const size_t name_length = strlen(name);
    if (name_length >= sizeof(next.name)) {
        return US_ERR_RANGE;
    }
    memcpy(next.name, name, name_length + 1);
    *product = next;
    return US_OK;
}

int us_product_reserve(us_product_t *product, int quantity) {
    if (!product || quantity < 0 || product->stock < 0) {
        return US_ERR_ARGUMENT;
    }
    if (quantity > product->stock) {
        return US_ERR_STOCK;
    }
    product->stock -= quantity;
    return US_OK;
}

int us_product_release(us_product_t *product, int quantity) {
    if (!product || quantity < 0 || product->stock < 0) {
        return US_ERR_ARGUMENT;
    }
    if (quantity > INT_MAX - product->stock) {
        return US_ERR_RANGE;
    }
    product->stock += quantity;
    return US_OK;
}
