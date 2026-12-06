#include "unishop/order.h"

#include <string.h>

int us_order_create(us_order_t *order, unsigned id, const char *username,
                    us_cart_t *cart, const char *coupon, int vip, int tax_basis_points) {
    if (!order || !username || !cart) {
        return US_ERR_ARGUMENT;
    }
    const size_t username_length = strlen(username);
    if (username_length == 0 || username_length >= sizeof(order->username)) {
        return US_ERR_ARGUMENT;
    }

    us_order_t next = {.id = id, .status = US_ORDER_NEW};
    int rc = us_calculate_total(cart, coupon, vip, tax_basis_points, &next.price);
    if (rc != US_OK) {
        return rc;
    }
    memcpy(next.username, username, username_length + 1);
    next.cart.count = cart->count;
    for (size_t i = 0; i < cart->count; ++i) {
        next.cart.lines[i].product = *cart->lines[i].product;
        next.cart.lines[i].quantity = cart->lines[i].quantity;
        next.inventory[i] = cart->lines[i].product;
    }

    for (size_t i = 0; i < next.cart.count; ++i) {
        rc = us_product_reserve(next.inventory[i], next.cart.lines[i].quantity);
        if (rc != US_OK) {
            while (i > 0) {
                --i;
                us_product_release(next.inventory[i], next.cart.lines[i].quantity);
            }
            return rc;
        }
    }
    *order = next;
    us_cart_clear(cart);
    return US_OK;
}

int us_order_pay(us_order_t *order) {
    if (!order) {
        return US_ERR_ARGUMENT;
    }
    if (order->status != US_ORDER_NEW) {
        return US_ERR_STATE;
    }
    memset(order->inventory, 0, sizeof(order->inventory));
    order->status = US_ORDER_PAID;
    return US_OK;
}

int us_order_ship(us_order_t *order) {
    if (!order) {
        return US_ERR_ARGUMENT;
    }
    if (order->status != US_ORDER_PAID) {
        return US_ERR_STATE;
    }
    order->status = US_ORDER_SHIPPED;
    return US_OK;
}

int us_order_cancel(us_order_t *order) {
    if (!order) {
        return US_ERR_ARGUMENT;
    }
    if (order->status != US_ORDER_NEW) {
        return US_ERR_STATE;
    }
    if (order->cart.count > US_CART_MAX) {
        return US_ERR_RANGE;
    }
    for (size_t i = 0; i < order->cart.count; ++i) {
        const int status = us_product_release(order->inventory[i], order->cart.lines[i].quantity);
        if (status != US_OK) {
            while (i > 0) {
                --i;
                us_product_reserve(order->inventory[i], order->cart.lines[i].quantity);
            }
            return status;
        }
    }
    memset(order->inventory, 0, sizeof(order->inventory));
    order->status = US_ORDER_CANCELLED;
    return US_OK;
}
