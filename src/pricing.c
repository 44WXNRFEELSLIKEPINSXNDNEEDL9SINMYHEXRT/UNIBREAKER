#include "unishop/pricing.h"

#include <string.h>

static int64_t rate_cents(int64_t amount, int basis_points) {
    const int64_t whole = (amount / 10000) * basis_points;
    const int64_t remainder = ((amount % 10000) * basis_points + 5000) / 10000;
    return whole + remainder;
}

int us_calculate_total(const us_cart_t *cart, const char *coupon, int vip,
                       int tax_basis_points, us_price_t *out) {
    if (!cart || !out || tax_basis_points < 0 || tax_basis_points > 10000) {
        return US_ERR_ARGUMENT;
    }
    us_price_t price = {0};
    int status = us_cart_subtotal_checked(cart, &price.subtotal);
    if (status != US_OK) {
        return status;
    }
    if (coupon && strcmp(coupon, "SAVE10") == 0 && price.subtotal >= 10000) {
        price.discount = rate_cents(price.subtotal, 1000);
    } else if (coupon && strcmp(coupon, "FIXED5") == 0) {
        price.discount = price.subtotal < 500 ? price.subtotal : 500;
    }
    if (vip) {
        price.discount += rate_cents(price.subtotal - price.discount, 500);
    }
    const int64_t discounted = price.subtotal - price.discount;
    price.tax = rate_cents(discounted, tax_basis_points);
    price.shipping = discounted >= 5000 ? 0 : 499;
    if (price.tax > INT64_MAX - discounted ||
        price.shipping > INT64_MAX - discounted - price.tax) {
        return US_ERR_RANGE;
    }
    price.total = discounted + price.tax + price.shipping;
    *out = price;
    return US_OK;
}
