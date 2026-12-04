/*
 * Launcher for the мавка programming language.
 *
 * Runs:  мавка -РМв1+=<завантажити_РМв1_бібм next to this launcher>:завантажити_РМв1_бібм [arguments...]
 *
 * The мавка executable comes from the launcher argument
 * "бібм -мавка <path to мавка> [script and arguments...]", then from the
 * MAVKA environment variable; "мавка" (looked up on PATH, ".exe" appended
 * automatically on Windows) is the fallback when neither is given.
 *
 * Build (plain entry point `main`, no -municode, no special linker flags):
 *   Windows (MinGW-w64):  gcc -o launcher.exe mavka_launcher.c
 *   Windows (MSVC):       cl /utf-8 /Fe:launcher.exe mavka_launcher.c
 *                         (this source file is UTF-8; /utf-8 makes the wide
 *                          string literals decode correctly)
 *   Linux / macOS:        cc -O2 -o launcher mavka_launcher.c
 *
 * Windows design notes:
 *   - The entry point is the plain ANSI `main`. The real command line is
 *     fetched loss-free in UTF-16 via GetCommandLineW() and parsed with
 *     CommandLineToArgvW(), so nothing depends on -municode or on how the
 *     CRT decoded the narrow argv.
 *   - Every string on the Windows side stays UTF-16 (wchar_t) from start to
 *     finish: executable path, бібм path, flag, arguments, child command
 *     line. No UTF-8 <-> UTF-16 round trips, no codepage games.
 *   - Console output goes through WriteConsoleW (Unicode, renders correctly
 *     everywhere, including Wine, whose console layer mis-decodes narrow
 *     UTF-8 bytes); redirected output is written as UTF-8 bytes.
 *   - On POSIX everything is narrow bytes (UTF-8), which is the native
 *     convention there.
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h> /* CommandLineToArgvW */
#include <wchar.h>    /* wcscmp, wcslen */
#else
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <stdint.h>      /* uint32_t */
#include <mach-o/dyld.h> /* _NSGetExecutablePath */
#endif
#endif

#ifdef _WIN32

/* Environment variable that overrides the path to the мавка executable. */
#define MAVKA_ENV L"MAVKA"

/* The runtime library looked up next to this launcher. */
#define BIBM_NAME L"завантажити_РМв1_бібм.dll"

/* The flag that tells мавка to load бібм, and the load name:
   -РМв1+=<library path>:завантажити_РМв1_бібм */
#define BIBM_FLAG L"-РМв1+="
#define BIBM_LOAD L"завантажити_РМв1_бібм"

/* The launcher flag that names the мавка executable:
   бібм -мавка <path to мавка> [script and arguments...] */
#define MAVKA_FLAG L"-мавка"

/* Fallback interpreter name when MAVKA is unset or empty. */
#define MAVKA_FALLBACK L"мавка"

/* ---------- wide string helpers ---------- */

static wchar_t *wstr_dup(const wchar_t *s)
{
  size_t len = wcslen(s) + 1;
  wchar_t *copy = malloc(len * sizeof(wchar_t));
  if (copy)
    memcpy(copy, s, len * sizeof(wchar_t));
  return copy;
}

/* Appends `text` to a dynamically allocated `s` (NULL means empty string).
   Returns the new pointer, or NULL on failure (frees `s` in that case). */
static wchar_t *wstr_append(wchar_t *s, const wchar_t *text)
{
  if (!text)
    return s;

  size_t used = s ? wcslen(s) : 0;
  size_t add = wcslen(text) + 1; /* including the L'\0' */

  wchar_t *tmp = realloc(s, (used + add) * sizeof(wchar_t));
  if (!tmp)
  {
    free(s);
    return NULL;
  }

  memcpy(tmp + used, text, add * sizeof(wchar_t));
  return tmp;
}

/* Decimal digits of `value` in a caller buffer of >= 11 wchar_t.
   Returns the pointer to the first digit. */
static wchar_t *wide_u32(unsigned long value, wchar_t buf[11])
{
  wchar_t *end = buf + 10;
  *end = L'\0';
  do
  {
    *--end = L'0' + (wchar_t)(value % 10);
    value /= 10;
  } while (value);
  return end;
}

/* ---------- wide path helpers ---------- */

static int is_path_sep_wide(wchar_t c)
{
  return c == L'/' || c == L'\\';
}

/* Directory part of `path` ("dir\file" -> "dir"); "." when `path` contains
   no separator. New string; NULL on out of memory. */
static wchar_t *parent_dir_wide(const wchar_t *path)
{
  wchar_t *dir = wstr_dup(path);
  if (!dir)
    return NULL;

  wchar_t *last_sep = NULL;
  for (wchar_t *p = dir; *p; p++)
    if (is_path_sep_wide(*p))
      last_sep = p;

  if (!last_sep)
  {
    free(dir);
    return wstr_dup(L".");
  }

  *last_sep = L'\0';
  return dir;
}

static wchar_t *path_join_wide(const wchar_t *dir, const wchar_t *name)
{
  wchar_t *joined = wstr_append(NULL, dir);
  joined = wstr_append(joined, L"\\");
  joined = wstr_append(joined, name);
  return joined;
}

/* ---------- platform functions ---------- */

/* Full path of this launcher, as a new wide string; NULL on failure. */
static wchar_t *get_executable_path(void)
{
  DWORD size = 256;
  wchar_t *buf = NULL;

  for (;;)
  {
    wchar_t *tmp = realloc(buf, size * sizeof(wchar_t));
    if (!tmp)
    {
      free(buf);
      return NULL;
    }
    buf = tmp;

    DWORD len = GetModuleFileNameW(NULL, buf, size);
    if (len == 0) /* API failure */
    {
      free(buf);
      return NULL;
    }
    if (len < size) /* fits and is null-terminated */
      return buf;

    size *= 2; /* may have been truncated: grow and retry */
  }
}

/* Value of the MAVKA environment variable, as a new wide string.
   NULL when unset/empty or out of memory. */
static wchar_t *get_env_mavka(void)
{
  DWORD size = GetEnvironmentVariableW(MAVKA_ENV, NULL, 0);
  if (size == 0)
    return NULL; /* unset or empty */

  wchar_t *value = malloc(size * sizeof(wchar_t));
  if (!value)
    return NULL;

  if (GetEnvironmentVariableW(MAVKA_ENV, value, size) == 0)
  {
    free(value);
    return NULL;
  }
  return value;
}

/* Writes one wide string to stdout (to_stderr == 0) or stderr. Real console
   handles get WriteConsoleW, so Unicode renders correctly everywhere,
   including Wine (whose console layer mis-decodes narrow UTF-8 bytes).
   Redirected handles get UTF-8 bytes instead. */
static void write_output(const wchar_t *s, int to_stderr)
{
  HANDLE handle = GetStdHandle(to_stderr ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
  DWORD mode = 0;
  if (handle != NULL && handle != INVALID_HANDLE_VALUE &&
      GetConsoleMode(handle, &mode))
  {
    DWORD written = 0;
    WriteConsoleW(handle, s, (DWORD)wcslen(s), &written, NULL);
    return;
  }

  /* not a console: emit UTF-8 bytes through stdio */
  int size = WideCharToMultiByte(CP_UTF8, 0, s, -1, NULL, 0, NULL, NULL);
  if (size <= 1)
    return;
  char *utf8 = malloc((size_t)size);
  if (!utf8)
    return;
  if (WideCharToMultiByte(CP_UTF8, 0, s, -1, utf8, size, NULL, NULL) == size)
    fwrite(utf8, 1, (size_t)size - 1, to_stderr ? stderr : stdout);
  free(utf8);
}

/* Quotes one argument per the MSVCRT command-line rules: spaces, tabs and
   empty strings force surrounding quotes; backslash runs before a quote
   are doubled; quotes inside are escaped as \".
   The output never exceeds 2*wcslen(arg) + 3 characters. */
static wchar_t *quote_windows_arg(const wchar_t *arg)
{
  size_t len = wcslen(arg);

  int quote = arg[0] == L'\0';
  for (const wchar_t *p = arg; !quote && *p; p++)
    if (*p == L' ' || *p == L'\t' || *p == L'"')
      quote = 1;

  wchar_t *out = malloc((2 * len + 3) * sizeof(wchar_t));
  if (!out)
    return NULL;

  if (!quote)
  {
    memcpy(out, arg, (len + 1) * sizeof(wchar_t));
    return out;
  }

  wchar_t *w = out;
  *w++ = L'"';
  size_t backslashes = 0;
  for (const wchar_t *p = arg; *p; p++)
  {
    if (*p == L'\\')
    {
      backslashes++;
    }
    else if (*p == L'"')
    {
      for (size_t i = 0; i < 2 * backslashes + 1; i++)
        *w++ = L'\\';
      *w++ = L'"';
      backslashes = 0;
    }
    else
    {
      for (size_t i = 0; i < backslashes; i++)
        *w++ = L'\\';
      *w++ = *p;
      backslashes = 0;
    }
  }
  for (size_t i = 0; i < 2 * backslashes; i++)
    *w++ = L'\\';
  *w++ = L'"';
  *w = L'\0';
  return out;
}

/* Builds the quoted wide command line, runs it, waits, and returns the
   child's exit code (127 when the child could not be started). */
static int run_process(wchar_t *const *args)
{
  wchar_t *cmdline = NULL;
  for (size_t i = 0; args[i]; i++)
  {
    wchar_t *quoted = quote_windows_arg(args[i]);
    if (!quoted)
    {
      free(cmdline);
      write_output(L"error: out of memory\n", 1);
      return 127;
    }

    if (i > 0)
      cmdline = wstr_append(cmdline, L" ");
    /* append unconditionally: wstr_append(NULL, ...) starts a new string */
    cmdline = wstr_append(cmdline, quoted);
    free(quoted);
    if (!cmdline)
    {
      write_output(L"error: out of memory\n", 1);
      return 127;
    }
  }

  STARTUPINFOW si;
  PROCESS_INFORMATION pi;
  ZeroMemory(&si, sizeof(si));
  ZeroMemory(&pi, sizeof(pi));
  si.cb = sizeof(si);

  /* lpApplicationName is NULL: the quoted first token names the module,
     ".exe" is appended when missing, PATH is searched. Handles are
     inherited so redirections (pipes, files) reach the child too. */
  if (!CreateProcessW(NULL, cmdline, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi))
  {
    wchar_t number[11];
    wchar_t *digits = wide_u32((unsigned long)GetLastError(), number);
    wchar_t *message = wstr_append(NULL, L"error: could not start ");
    if (message)
      message = wstr_append(message, args[0]);
    if (message)
      message = wstr_append(message, L" (Win32 error ");
    if (message)
      message = wstr_append(message, digits);
    if (message)
      message = wstr_append(message, L")\n");
    write_output(message ? message
                         : L"error: could not start the interpreter\n",
                 1);
    free(message);
    free(cmdline);
    return 127;
  }
  free(cmdline); /* CreateProcessW has copied what it needs */

  WaitForSingleObject(pi.hProcess, INFINITE);

  DWORD exit_code = 127;
  GetExitCodeProcess(pi.hProcess, &exit_code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return (int)exit_code;
}

static int launcher_main(int argc, wchar_t **argv)
{
  /* scan the launcher arguments: -мавка <path> names the interpreter
     and is consumed here (never forwarded to мавка); everything else,
     including later -мавка occurrences, is forwarded unchanged */
  wchar_t *arg_mavka = NULL;
  for (int i = 1; i < argc; i++)
  {
    if (wcscmp(argv[i], MAVKA_FLAG) == 0)
    {
      if (i + 1 >= argc)
      {
        write_output(L"error: -мавка requires a path to the мавка executable\n", 1);
        return 2;
      }
      arg_mavka = argv[i + 1];
      break; /* first occurrence wins; the rest are forwarded as-is */
    }
  }

  /* the interpreter path: -мавка argument, then the MAVKA environment
     variable, with "мавка" as the fallback when neither is given */
  wchar_t *env_mavka = get_env_mavka();
  const wchar_t *path_to_mavka =
      (arg_mavka && *arg_mavka)   ? arg_mavka
      : (env_mavka && *env_mavka) ? env_mavka
                                  : MAVKA_FALLBACK;

  wchar_t *exe_path = get_executable_path();
  if (!exe_path)
  {
    write_output(L"error: could not determine the path to the executable\n", 1);
    free(env_mavka);
    return 1;
  }

  wchar_t *exe_dir = parent_dir_wide(exe_path);
  free(exe_path);
  if (!exe_dir)
  {
    write_output(L"error: out of memory\n", 1);
    free(env_mavka);
    return 1;
  }

  wchar_t *path_to_bibm = path_join_wide(exe_dir, BIBM_NAME);
  free(exe_dir);
  if (!path_to_bibm)
  {
    write_output(L"error: out of memory\n", 1);
    free(env_mavka);
    return 1;
  }

  /* the flag that loads бібм into мавка:
     -РМв1+=<library path>:<load name> */
  wchar_t *bibm_flag = wstr_append(NULL, BIBM_FLAG);
  bibm_flag = wstr_append(bibm_flag, path_to_bibm);
  bibm_flag = wstr_append(bibm_flag, L":");
  bibm_flag = wstr_append(bibm_flag, BIBM_LOAD);
  free(path_to_bibm);
  if (!bibm_flag)
  {
    write_output(L"error: out of memory\n", 1);
    free(env_mavka);
    return 1;
  }

  /* command: мавка, -РМв1+=<бібм>, then everything from argv[1] on;
     slots: args[0] мавка, args[1] flag, args[2..argc] extra, NULL sentinel */
  wchar_t **args = calloc((size_t)argc + 2, sizeof(wchar_t *));
  if (!args)
  {
    write_output(L"error: out of memory\n", 1);
    free(bibm_flag);
    free(env_mavka);
    return 1;
  }

  args[0] = wstr_dup(path_to_mavka);
  int ok = args[0] != NULL;
  args[1] = bibm_flag; /* ownership moved into args */
  size_t n = 2;        /* args[0] and args[1] are filled; args stays contiguous */
  for (int i = 1; ok && i < argc; i++)
  {
    /* skip the consumed pair: -мавка and the path that follows it */
    if (arg_mavka && wcscmp(argv[i], MAVKA_FLAG) == 0)
    {
      i++; /* the path itself, already validated in the scan above */
      continue;
    }
    args[n] = wstr_dup(argv[i]);
    ok = args[n] != NULL;
    n++;
  }

  int status;
  if (ok)
  {
    write_output(L"Executing command:", 0);
    for (size_t i = 0; args[i]; i++)
    {
      write_output(L" ", 0);
      write_output(args[i], 0);
    }
    write_output(L"\n", 0);
    fflush(stdout);

    status = run_process(args);
  }
  else
  {
    write_output(L"error: out of memory\n", 1);
    status = 1;
  }

  for (size_t i = 0; args[i]; i++)
    free(args[i]);
  free(args);
  free(env_mavka);
  return status;
}

/* Plain ANSI entry point — the launcher builds with a plain gcc/cl
   invocation, no -municode. The real command line is fetched loss-free in
   UTF-16 from GetCommandLineW() and parsed with CommandLineToArgvW(). */
int main(void)
{
  int argc = 0;
  wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (!argv)
  {
    write_output(L"error: could not parse the command line\n", 1);
    return 1;
  }

  int status = launcher_main(argc, argv);

  LocalFree(argv);
  return status;
}

#else /* POSIX (Linux, macOS, ...) */

/* Environment variable that overrides the path to the мавка executable. */
#define MAVKA_ENV "MAVKA"

/* The runtime library, with each platform's dynamic-library extension. */
#ifdef __APPLE__
#define BIBM_NAME "завантажити_РМв1_бібм.dynlib"
#else
#define BIBM_NAME "завантажити_РМв1_бібм.so"
#endif

/* The flag that tells мавка to load бібм, and the load name:
   -РМв1+=<library path>:завантажити_РМв1_бібм */
#define BIBM_FLAG "-РМв1+="
#define BIBM_LOAD "завантажити_РМв1_бібм"

/* The launcher flag that names the мавка executable:
   бібм -мавка <path to мавка> [script and arguments...] */
#define MAVKA_FLAG "-мавка"

/* Fallback interpreter name when MAVKA is unset or empty. */
#define MAVKA_FALLBACK "мавка"

/* ---------- string helpers (paths and arguments are UTF-8 bytes) ---------- */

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

  memcpy(tmp + used, text, add);
  return tmp;
}

/* ---------- path helpers ---------- */

static int is_path_sep(char c)
{
  return c == '/';
}

/* Directory part of `path` ("dir/file" -> "dir"); "." when `path` contains
   no separator. New string; NULL on out of memory. */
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
  char *joined = str_append(NULL, dir);
  joined = str_append(joined, "/");
  joined = str_append(joined, name);
  return joined;
}

/* ---------- platform functions ---------- */

/* Full path of this launcher (symlinks resolved), as a new string;
   NULL on failure. */
#ifdef __APPLE__ /* macOS: _NSGetExecutablePath + realpath */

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

#endif /* __APPLE__ */

/* Value of the MAVKA environment variable, as a new string.
   NULL when unset/empty or out of memory. */
static char *get_env_mavka(void)
{
  const char *value = getenv(MAVKA_ENV);
  return (value && *value) ? str_dup(value) : NULL;
}

/* Runs the command with fork/execvp, waits, and returns the child's exit
   code (127 when the child could not be started, 128+signal on signals —
   the shell convention). */
static int run_process(char *const *args)
{
  fflush(stdout); /* nothing of ours should appear twice after fork() */

  pid_t pid = fork();
  if (pid < 0)
  {
    fprintf(stderr, "error: fork failed: %s\n", strerror(errno));
    return 127;
  }

  if (pid == 0)
  {
    execvp(args[0], args);
    /* exec failed: nothing else runs in this copy of the process */
    if (errno == ENOENT)
      fprintf(stderr, "error: %s: command not found\n", args[0]);
    else
      fprintf(stderr, "error: could not run %s: %s\n", args[0], strerror(errno));
    _exit(127);
  }

  /* like system(): let Ctrl+C and Ctrl+\ reach the child only */
  void (*old_sigint)(int) = signal(SIGINT, SIG_IGN);
  void (*old_sigquit)(int) = signal(SIGQUIT, SIG_IGN);

  int status = 0;
  pid_t waited;
  do
  {
    waited = waitpid(pid, &status, 0);
  } while (waited < 0 && errno == EINTR);

  signal(SIGINT, old_sigint);
  signal(SIGQUIT, old_sigquit);

  if (waited < 0)
    return 127;
  if (WIFEXITED(status))
    return WEXITSTATUS(status);
  if (WIFSIGNALED(status))
    return 128 + WTERMSIG(status);
  return 127;
}

static int launcher_main(int argc, char **argv)
{
  /* scan the launcher arguments: -мавка <path> names the interpreter
     and is consumed here (never forwarded to мавка); everything else,
     including later -мавка occurrences, is forwarded unchanged */
  char *arg_mavka = NULL;
  for (int i = 1; i < argc; i++)
  {
    if (strcmp(argv[i], MAVKA_FLAG) == 0)
    {
      if (i + 1 >= argc)
      {
        fprintf(stderr, "error: -мавка requires a path to the мавка executable\n");
        return 2;
      }
      arg_mavka = argv[i + 1];
      break; /* first occurrence wins; the rest are forwarded as-is */
    }
  }

  /* the interpreter path: -мавка argument, then the MAVKA environment
     variable, with "мавка" as the fallback when neither is given */
  char *env_mavka = get_env_mavka();
  const char *path_to_mavka =
      (arg_mavka && *arg_mavka)   ? arg_mavka
      : (env_mavka && *env_mavka) ? env_mavka
                                  : MAVKA_FALLBACK;

  char *exe_path = get_executable_path();
  if (!exe_path)
  {
    fprintf(stderr, "error: could not determine the path to the executable\n");
    free(env_mavka);
    return 1;
  }

  char *exe_dir = parent_dir(exe_path);
  free(exe_path);
  if (!exe_dir)
  {
    fprintf(stderr, "error: out of memory\n");
    free(env_mavka);
    return 1;
  }

  char *path_to_bibm = path_join(exe_dir, BIBM_NAME);
  free(exe_dir);
  if (!path_to_bibm)
  {
    fprintf(stderr, "error: out of memory\n");
    free(env_mavka);
    return 1;
  }

  /* the flag that loads бібм into мавка:
     -РМв1+=<library path>:<load name> */
  char *bibm_flag = str_append(NULL, BIBM_FLAG);
  bibm_flag = str_append(bibm_flag, path_to_bibm);
  bibm_flag = str_append(bibm_flag, ":");
  bibm_flag = str_append(bibm_flag, BIBM_LOAD);
  free(path_to_bibm);
  if (!bibm_flag)
  {
    fprintf(stderr, "error: out of memory\n");
    free(env_mavka);
    return 1;
  }

  /* command: мавка, -РМв1+=<бібм>, then everything from argv[1] on;
     slots: args[0] мавка, args[1] flag, args[2..argc] extra, NULL sentinel */
  char **args = calloc((size_t)argc + 2, sizeof(char *));
  if (!args)
  {
    fprintf(stderr, "error: out of memory\n");
    free(bibm_flag);
    free(env_mavka);
    return 1;
  }

  args[0] = str_dup(path_to_mavka);
  int ok = args[0] != NULL;
  args[1] = bibm_flag; /* ownership moved into args */
  size_t n = 2;        /* args[0] and args[1] are filled; args stays contiguous */
  for (int i = 1; ok && i < argc; i++)
  {
    /* skip the consumed pair: -мавка and the path that follows it */
    if (arg_mavka && strcmp(argv[i], MAVKA_FLAG) == 0)
    {
      i++; /* the path itself, already validated in the scan above */
      continue;
    }
    args[n] = str_dup(argv[i]);
    ok = args[n] != NULL;
    n++;
  }

  int status;
  if (ok)
  {
    printf("Executing command:");
    for (size_t i = 0; args[i]; i++)
      printf(" %s", args[i]);
    printf("\n");
    fflush(stdout);

    status = run_process(args);
  }
  else
  {
    fprintf(stderr, "error: out of memory\n");
    status = 1;
  }

  for (size_t i = 0; args[i]; i++)
    free(args[i]);
  free(args);
  free(env_mavka);
  return status;
}

int main(int argc, char **argv)
{
  return launcher_main(argc, argv);
}

#endif /* _WIN32 */