#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <stdint.h>      /* uint32_t */
#include <mach-o/dyld.h> /* _NSGetExecutablePath */
#else
#include <unistd.h>
#endif

/* Environment variable that overrides the path to the мавка executable. */
#define MAVKA_ENV "MAVKA"

/* The runtime library, with each platform's dynamic-library extension:
   .dll on Windows, .dynlib on macOS, .so elsewhere. */
#ifdef _WIN32
#define BIBM_NAME "завантажити_РМв1_бібм.dll"
#elif defined(__APPLE__)
#define BIBM_NAME "завантажити_РМв1_бібм.dynlib"
#else
#define BIBM_NAME "завантажити_РМв1_бібм.so"
#endif

/* ---------- string helpers ---------- */

static char *str_dup(const char *s)
{
  size_t len = strlen(s) + 1;
  char *copy = malloc(len);
  if (copy)
    memcpy(copy, s, len);
  return copy;
}

/* Appends `text` to a dynamically allocated `s` (NULL means empty string).
   Returns the new pointer, or NULL on failure (frees `s` in that case). */
static char *str_append(char *s, const char *text)
{
  if (!text)
    return s;

  size_t used = s ? strlen(s) : 0;
  size_t add = strlen(text) + 1; /* including the '\0' */

  char *tmp = realloc(s, used + add);
  if (!tmp)
  {
    free(s);
    return NULL;
  }

  memcpy(tmp + used, text, add); /* copies `text` and its '\0' */
  return tmp;
}

/* ---------- path helpers ---------- */

static int is_path_sep(char c)
{
  if (c == '/')
    return 1;
#ifdef _WIN32
  if (c == '\\')
    return 1;
#endif
  return 0;
}

/* Directory part of `path` ("dir/file" -> "dir"). Returns "." if `path`
   contains no separator. */
static char *parent_dir(const char *path)
{
  char *dir = str_dup(path);
  if (!dir)
    return NULL;

  char *last_sep = NULL;
  for (char *p = dir; *p; p++)
    if (is_path_sep(*p))
      last_sep = p;

  if (!last_sep)
  {
    free(dir);
    return str_dup(".");
  }

  *last_sep = '\0';
  return dir;
}

static char *path_join(const char *dir, const char *name)
{
#ifdef _WIN32
  const char *sep = "\\";
#else
  const char *sep = "/";
#endif
  char *joined = str_append(NULL, dir);
  joined = str_append(joined, sep);
  joined = str_append(joined, name);
  return joined;
}

/* ---------- platform: path to the running executable ---------- */

#ifdef _WIN32

static char *get_executable_path(void)
{
  size_t size = 256;
  char *buf = NULL;

  for (;;)
  {
    char *tmp = realloc(buf, size);
    if (!tmp)
    {
      free(buf);
      return NULL;
    }
    buf = tmp;

    DWORD len = GetModuleFileNameA(NULL, buf, (DWORD)size);
    if (len == 0) /* API failure */
    {
      free(buf);
      return NULL;
    }
    if ((size_t)len + 1 < size) /* fits, definitely not truncated */
    {
      buf[len] = '\0';
      return buf;
    }

    size *= 2; /* may have been truncated: grow and retry */
  }
}

#elif defined(__APPLE__) /* macOS */

static char *get_executable_path(void)
{
  uint32_t size = 256;
  char *buf = NULL;

  for (;;)
  {
    char *tmp = realloc(buf, size);
    if (!tmp)
    {
      free(buf);
      return NULL;
    }
    buf = tmp;

    if (_NSGetExecutablePath(buf, &size) == 0)
    {
      /* the returned path may still contain symlinks; resolve them
         so the library is looked up next to the real executable */
      char *resolved = realpath(buf, NULL);
      free(buf);
      return resolved; /* NULL if resolution failed */
    }

    /* buffer too small: `size` now holds the required size — retry */
  }
}

#else /* Linux: /proc/self/exe */

static char *get_executable_path(void)
{
  size_t size = 256;
  char *buf = NULL;

  for (;;)
  {
    char *tmp = realloc(buf, size);
    if (!tmp)
    {
      free(buf);
      return NULL;
    }
    buf = tmp;

    ssize_t len = readlink("/proc/self/exe", buf, size - 1);
    if (len < 0)
    {
      free(buf);
      return NULL;
    }
    if ((size_t)len < size - 1) /* entire path fit without truncation */
    {
      buf[len] = '\0';
      return buf;
    }

    size *= 2;
  }
}

#endif

/* ---------- command line ---------- */

/* Builds "<mavka> -РМв1+=<bibm> <arg1> <arg2> ...":
   everything in argv[1..argc-1] is forwarded to мавка unchanged. */
static char *build_command(const char *path_to_mavka,
                           const char *path_to_bibm,
                           int argc, char **argv)
{
  char *cmd = str_append(NULL, path_to_mavka);
  cmd = str_append(cmd, " -РМв1+=");
  cmd = str_append(cmd, path_to_bibm);
  cmd = str_append(cmd, ":");
  cmd = str_append(cmd, "завантажити_РМв1_бібм");

  for (int i = 1; cmd && i < argc; i++)
  {
    cmd = str_append(cmd, " ");
    if (cmd)
      cmd = str_append(cmd, argv[i]);
  }

  return cmd;
}

int main(int argc, char **argv)
{
  /* the interpreter path comes from the environment, with "мавка"
     as the fallback when the variable is unset or empty */
  const char *env_mavka = getenv(MAVKA_ENV);
  const char *path_to_mavka = (env_mavka && *env_mavka) ? env_mavka : "мавка";

  char *exe_path = get_executable_path();
  if (!exe_path)
  {
    fprintf(stderr, "error: could not determine the path to the executable\n");
    return 1;
  }

  char *exe_dir = parent_dir(exe_path);
  free(exe_path);
  if (!exe_dir)
  {
    fprintf(stderr, "error: out of memory\n");
    return 1;
  }

  char *path_to_bibm = path_join(exe_dir, BIBM_NAME);
  free(exe_dir);
  if (!path_to_bibm)
  {
    fprintf(stderr, "error: out of memory\n");
    return 1;
  }

  char *cmd = build_command(path_to_mavka, path_to_bibm, argc, argv);
  free(path_to_bibm);
  if (!cmd)
  {
    fprintf(stderr, "error: out of memory\n");
    return 1;
  }

  printf("Executing command: %s\n", cmd);

  int status = system(cmd);
  free(cmd);
  return status;
}