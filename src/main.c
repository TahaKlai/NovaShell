#include "shell.h"
int status, done;

static char *lines[100];
static size_t used;
static int history, quiet;
int show_history(void) {
  if (!history) {
    puts("History disabled. Start with --history to enable.");
    return 0;
  }
  for (size_t i = 0; i < used; i++)
    printf("%3zu  %s\n", i + 1, lines[i]);
  return 0;
}
static void remember(char *line) {
  if (!history || isspace((unsigned char)*line))
    return;
  char *copy = strdup(line);
  if (!copy) {
    perror("history");
    return;
  }
  if (used == 100) {
    free(lines[0]);
    memmove(lines, lines + 1, 99 * sizeof *lines);
    used--;
  }
  lines[used++] = copy;
}
void help(void) {
  puts("NovaShell  |  ./novash [-q|--quiet] [--history]\n"
       "  Navigate   cd [path]   pwd   exit [status]\n"
       "  Variables  export NAME=value   unset NAME   $NAME   $?\n"
       "  Connect    |   <   >   >>   2>   &&   ||\n"
       "  Jobs       command &   jobs   fg [%id]   bg [%id]\n"
       "  Session    help   history (opt in, memory only)   Ctrl+D to exit");
}
static void prompt(void) {
  const char *term = getenv("TERM");
  int color = isatty(1) && !getenv("NO_COLOR") && term && strcmp(term, "dumb");
  char *path = getcwd(NULL, 0), *base = path ? strrchr(path, '/') : NULL;
  if (base && base[1])
    base++;
  else if (!base)
    base = "?";
  if (color)
    printf("\033[1;96m✦ nova\033[0m  \033[36m");
  else
    printf("nova  ");
  for (char *p = base; *p; p++)
    putchar(isprint((unsigned char)*p) ? *p : '?');
  if (color)
    printf("\033[0m");
  if (status)
    printf(" %s[%d]%s", color ? "\033[91m" : "", status,
           color ? "\033[0m" : "");
  printf(color ? " \033[1;96m❯\033[0m " : " > ");
  fflush(stdout);
  free(path);
}
int main(int argc, char **argv) {
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-q") || !strcmp(argv[i], "--quiet"))
      quiet = 1;
    else if (!strcmp(argv[i], "--history"))
      history = isatty(0);
    else if (!strcmp(argv[i], "--help")) {
      help();
      return 0;
    } else {
      fprintf(stderr, "unknown option: %s\n", argv[i]);
      return 2;
    }
  }

  init_jobs();
  char *line = NULL;
  size_t cap = 0;
  while (!done) {
    if (!quiet && isatty(0) && isatty(1))
      prompt();
    if (!ready())
      continue;
    ssize_t len = getline(&line, &cap, stdin);
    if (len < 0)
      break;
    if (line[len - 1] == '\n')
      line[len - 1] = 0;
    char **v = lex(line);
    if (!v) {
      status = 2;
      continue;
    }
    if (*v) {
      remember(line);
      status = run(v);
    }
    release(v);
  }
  for (size_t i = 0; i < used; i++)
    free(lines[i]);
  finish_jobs();
  free(line);
  return status;
}
