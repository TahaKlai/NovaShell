#include "shell.h"
int status, done;
int main(void) {
  init_jobs();
  char *line = NULL;
  size_t cap = 0;
  while (!done) {
    if (isatty(0)) {
      printf("nova > ");
      fflush(stdout);
    }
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
    if (*v)
      status = run(v);
    release(v);
  }
  finish_jobs();
  free(line);
  return status;
}
