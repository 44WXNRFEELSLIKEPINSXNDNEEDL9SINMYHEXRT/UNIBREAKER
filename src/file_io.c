#define _POSIX_C_SOURCE 200809L

#include "internal.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int us_write_atomic(const char *path, us_stream_writer writer, const void *context) {
    static const char suffix[] = ".unishop-XXXXXX";
    const char *separator = strrchr(path, '/');
    const size_t prefix = separator ? (size_t)(separator - path) + 1 : 0;
    if (path[prefix] == '\0' || prefix > SIZE_MAX - sizeof(suffix)) {
        return US_ERR_IO;
    }
    char *temporary = malloc(prefix + sizeof(suffix));
    if (!temporary) {
        return US_ERR_MEMORY;
    }
    memcpy(temporary, path, prefix);
    memcpy(temporary + prefix, suffix, sizeof(suffix));
    const int fd = mkstemp(temporary);
    if (fd < 0) {
        free(temporary);
        return US_ERR_IO;
    }

    int status = US_ERR_IO;
    FILE *file = fdopen(fd, "wb");
    if (file) {
        status = writer(file, context);
        if (fclose(file) != 0 && status == US_OK) {
            status = US_ERR_IO;
        }
    } else {
        close(fd);
    }
    if (status == US_OK && rename(temporary, path) != 0) {
        status = US_ERR_IO;
    }
    if (status != US_OK) {
        unlink(temporary);
    }
    free(temporary);
    return status;
}
