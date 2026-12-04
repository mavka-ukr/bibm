#ifndef MAVKA_BIB_H
#define MAVKA_BIB_H

#include <stdint.h>
#include <stddef.h>

typedef void (*MavkaBibReadFileCallback)(uint8_t *data, size_t size, size_t error, void *arg);

void *mavka_bib_malloc(void *ctx, size_t size);
void *mavka_bib_realloc(void *ctx, void *value, size_t new_size);
void mavka_bib_free(void *ctx, void *value);

void mavka_bib_read_file_async(
    void *ctx,
    char *path_data,
    size_t path_size,
    MavkaBibReadFileCallback callback,
    void *arg);

#endif // MAVKA_BIB_H