#include <stdlib.h>
#include <string.h>

#include "unishop/files.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size > US_PRODUCT_LINE_MAX + 1) {
        return 0;
    }

    us_product_t product;
    uint8_t original[sizeof(product)];
    memset(&product, 0x5a, sizeof(product));
    memcpy(original, &product, sizeof(original));
    const int status = us_parse_product_line(data, size, &product);
    if (status != US_OK) {
        if (memcmp(&product, original, sizeof(product)) != 0) {
            abort();
        }
        return 0;
    }

    if (size > US_PRODUCT_LINE_MAX ||
        !memchr(product.sku, '\0', sizeof(product.sku)) ||
        !memchr(product.name, '\0', sizeof(product.name))) {
        abort();
    }
    us_product_t canonical;
    if (us_product_init(&canonical, product.sku, product.name, product.price_cents,
                        product.stock) != US_OK || strcmp(canonical.sku, product.sku) != 0) {
        abort();
    }
    return 0;
}
