#include <stdio.h>
#include "./tsil.h"
#include "./mavka_bib.h"

static int mavka_bib_read_file(
    void *ctx,
    char *path_data,
    size_t path_size,
    uint8_t **out_data,
    size_t *out_size)
{
  FILE *f = fopen(path_data, "rb");
  if (!f)
  {
    return -1;
  }

  fseek(f, 0, SEEK_END);
  *out_size = ftell(f);
  fseek(f, 0, SEEK_SET);

  *out_data = (uint8_t *)mavka_bib_malloc(ctx, *out_size);
  if (!(*out_data))
  {
    fclose(f);
    return -1;
  }

  size_t read = fread(*out_data, 1, *out_size, f);
  fclose(f);

  if (read != *out_size)
  {
    mavka_bib_free(ctx, *out_data);
    return -1;
  }

  return 0;
}

void mavka_bib_read_file_async(
    void *ctx,
    char *path_data,
    size_t path_size,
    MavkaBibReadFileCallback callback,
    void *arg)
{
  uint8_t *out_data;
  size_t out_size;

  int res = mavka_bib_read_file(ctx, path_data, path_size, &out_data, &out_size);
  if (res != 0)
  {
    callback(NULL, 0, 1, arg);
    return;
  }

  callback(out_data, out_size, 0, arg);
}
