#include "unishop/cart.h"

#include <limits.h>
#include <string.h>

#include "internal.h"

void us_cart_init(us_cart_t *cart) {
    if (cart) {
        cart->count = 0;
    }
}

int us_cart_add(us_cart_t *cart, us_product_t *product, int quantity) {
    if (!cart || !us_product_is_valid(product) || quantity < 0) {
        return US_ERR_ARGUMENT;
    }
    if (cart->count > US_CART_MAX) {
        return US_ERR_RANGE;
    }
    for (size_t i = 0; i < cart->count; ++i) {
        us_cart_line_t *line = &cart->lines[i];
        if (!us_product_is_valid(line->product) || line->quantity < 0) {
            return US_ERR_ARGUMENT;
        }
        if (strcmp(line->product->sku, product->sku) == 0) {
            if (quantity > INT_MAX - line->quantity) {
                return US_ERR_RANGE;
            }
            line->quantity += quantity;
            return US_OK;
        }
    }
    if (cart->count == US_CART_MAX) {
        return US_ERR_RANGE;
    }
    cart->lines[cart->count].product = product;
    cart->lines[cart->count].quantity = quantity;
    cart->count++;
    return US_OK;
}

int us_cart_remove(us_cart_t *cart, const char *sku) {
    if (!cart || !sku) {
        return US_ERR_ARGUMENT;
    }
    if (cart->count > US_CART_MAX) {
        return US_ERR_RANGE;
    }
    char normalized[US_SKU_MAX];
    int status = us_normalize_sku(sku, normalized);
    if (status != US_OK) {
        return status;
    }
    for (size_t i = 0; i < cart->count; ++i) {
        if (!us_product_is_valid(cart->lines[i].product)) {
            return US_ERR_ARGUMENT;
        }
        if (strcmp(cart->lines[i].product->sku, normalized) == 0) {
            const size_t remaining = cart->count - i - 1;
            if (remaining > 0) {
                memmove(&cart->lines[i], &cart->lines[i + 1],
                        remaining * sizeof(cart->lines[0]));
            }
            cart->lines[--cart->count] = (us_cart_line_t){0};
            return US_OK;
        }
    }
    return US_OK;
}

int64_t us_cart_subtotal(const us_cart_t *cart) {
    if (!cart) {
        return 0;
    }
    int64_t subtotal;
    const int status = us_cart_subtotal_checked(cart, &subtotal);
    return status == US_OK ? subtotal : status;
}

int us_cart_subtotal_checked(const us_cart_t *cart, int64_t *subtotal) {
    if (!cart || !subtotal) {
        return US_ERR_ARGUMENT;
    }
    if (cart->count > US_CART_MAX) {
        return US_ERR_RANGE;
    }
    int64_t total = 0;
    for (size_t i = 0; i < cart->count; ++i) {
        const us_cart_line_t *line = &cart->lines[i];
        if (!us_product_is_valid(line->product) || line->quantity < 0) {
            return US_ERR_ARGUMENT;
        }
        const int64_t price = line->product->price_cents;
        if (line->quantity != 0 && price > INT64_MAX / line->quantity) {
            return US_ERR_RANGE;
        }
        const int64_t amount = price * line->quantity;
        if (amount > INT64_MAX - total) {
            return US_ERR_RANGE;
        }
        total += amount;
    }
    *subtotal = total;
    return US_OK;
}

void us_cart_clear(us_cart_t *cart) {
    if (cart) {
        cart->count = 0;
    }
}
