#include "shell.h"
static int redirect(char *s) {
  return *s == '<' || *s == '>' || !strcmp(s, "2>");
}
static int separator(char *s) { return !strcmp(s, "|"); }
int run(char **v) {
  size_t n = 0;
  while (v[n])
    n++;
  Command *cmd = calloc(n + 1, sizeof *cmd);
  char **args = calloc(2 * n + 1, sizeof *args);
  Redirect *red = calloc(n, sizeof *red);
  int rc = 1;
  if (!cmd || !args || !red) {
    perror("calloc");
    goto end;
  }
  size_t i = 0, a = 0, r = 0, k = 0;
  for (;;) {
    Command *c = &cmd[k++];
    c->argv = args + a;
    c->red = red + r;
    while (v[i] && !separator(v[i])) {
      char *word = v[i++];
      if (redirect(word)) {
        if (!v[i] || separator(v[i]) || redirect(v[i]))
          goto syntax;
        int fd = *word == '<' ? 0 : *word == '2' ? 2 : 1;
        int flags =
            fd ? O_CREAT | O_WRONLY | (!strcmp(word, ">>") ? O_APPEND : O_TRUNC)
               : O_RDONLY;
        red[r++] = (Redirect){fd, flags, v[i++]};
        c->nr++;
      } else {
        args[a++] = word;
        c->argc++;
      }
    }
    if (!c->argc)
      goto syntax;
    a++;
    if (!v[i])
      break;
    i++;
  }
  for (size_t j = 0; j < n; j++) {
    char *s = expand(v[j]);
    if (!s) {
      perror("expand");
      goto end;
    }
    for (size_t b = 0; b < a; b++)
      if (args[b] == v[j])
        args[b] = s;
    for (size_t b = 0; b < r; b++)
      if (red[b].path == v[j])
        red[b].path = s;
    free(v[j]);
    v[j] = s;
  }
  rc = execute(cmd, k);
  goto end;
syntax:
  fprintf(stderr, "syntax error near token %zu\n", i + 1);
  rc = 2;
end:
  free(args);
  free(red);
  free(cmd);
  return rc;
}
