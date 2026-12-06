#ifndef UNISHOP_INTERNAL_H
#define UNISHOP_INTERNAL_H

#include <stdbool.h>

#include "unishop/product.h"

int us_normalize_sku(const char *input, char output[US_SKU_MAX]);
bool us_product_is_valid(const us_product_t *product);

#endif
