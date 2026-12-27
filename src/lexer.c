#include "shell.h"
void release(char **v) {
  for (size_t i = 0; v[i]; i++)
    free(v[i]);
  free(v);
}
char **lex(char *s) {
  char **v = calloc(strlen(s) + 1, sizeof *v);
  if (!v)
    return NULL;
  size_t n = 0;
  while (*s) {
    if (isspace((unsigned char)*s)) {
      s++;
      continue;
    }
    char *start = s, q = 0;
    if (!strncmp(s, "2>", 2) || !strncmp(s, ">>", 2))
      s += 2;
    else if (strchr("|<>", *s))
      s++;
    else
      while (*s && (q || (!isspace((unsigned char)*s) && !strchr("|<>", *s)))) {
        if (*s == '\\' && q != '\'') {
          if (!*++s) {
            fprintf(stderr, "unfinished escape\n");
            goto bad;
          }
        } else if (q == *s)
          q = 0;
        else if (!q && (*s == '\'' || *s == '"'))
          q = *s;
        s++;
      }
    if (q) {
      fprintf(stderr, "unfinished quote\n");
      goto bad;
    }
    v[n++] = strndup(start, s - start);
    if (!v[n - 1])
      goto bad;
  }
  return v;
bad:
  release(v);
  return NULL;
}

char *expand(char *s) {
  char q = 0, *out = malloc(strlen(s) + 1), *p = out;
  if (!p)
    return NULL;
  for (char *a = s; *a; a++) {
    if (*a == '\\' && q != '\'')
      *p++ = *++a;
    else if (q == *a)
      q = 0;
    else if (!q && (*a == '\'' || *a == '"'))
      q = *a;
    else
      *p++ = *a;
  }
  *p = 0;
  return out;
}
