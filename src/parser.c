#include "shell.h"
static int redirect(char *s) {
  return *s == '<' || *s == '>' || !strcmp(s, "2>");
}
static int separator(char *s) { return *s == '|' || *s == '&'; }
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
    c->op = v[i];
    if (!v[i])
      break;
    if (!strcmp(v[i], "&")) {
      if (v[i + 1])
        goto syntax;
      for (size_t t = 0; t + 1 < k; t++)
        if (strcmp(cmd[t].op, "|"))
          goto syntax;
      break;
    }
    i++;
  }
  char **owned = calloc(n + 1, sizeof *owned);
  if (!owned)
    goto end;
  size_t used = 0;
  int take = 1;
  for (size_t first = 0; first < k;) {
    size_t last = first;
    while (cmd[last].op && !strcmp(cmd[last].op, "|"))
      last++;
    if (take) {
      for (size_t j = first; j <= last; j++) {
        Command *c = &cmd[j];
        for (size_t b = 0; b < c->argc + c->nr; b++) {
          char **slot = b < c->argc ? &c->argv[b] : &c->red[b - c->argc].path;
          *slot = owned[used++] = expand(*slot);
          if (!*slot) {
            perror("expand");
            release(owned);
            goto end;
          }
        }
      }
      status = execute(cmd + first, last - first + 1,
                       cmd[last].op && !strcmp(cmd[last].op, "&"));
      if (done)
        break;
    }
    char *op = cmd[last].op;
    take = op && (!strcmp(op, "&&") ? status == 0 : status != 0);
    first = last + 1;
  }
  release(owned);
  rc = status;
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
