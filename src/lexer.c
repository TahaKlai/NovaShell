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
    if (!strncmp(s, "&&", 2) || !strncmp(s, "||", 2) || !strncmp(s, "2>", 2) ||
        !strncmp(s, ">>", 2))
      s += 2;
    else if (strchr("|<>&", *s))
      s++;
    else
      while (*s &&
             (q || (!isspace((unsigned char)*s) && !strchr("|<>&", *s)))) {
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

int valid_name(const char *s) {
  if (!isalpha((unsigned char)*s) && *s != '_')
    return 0;
  while (*++s)
    if (!isalnum((unsigned char)*s) && *s != '_')
      return 0;
  return 1;
}
char *expand(char *s) {
  size_t cap = strlen(s) + 1, n = 0;
  char q = 0, *out = malloc(cap);
  if (!out)
    return NULL;
  for (char *a = s; *a; a++) {
    if (*a == '\\' && q != '\'')
      out[n++] = *++a;
    else if (q == *a)
      q = 0;
    else if (!q && (*a == '\'' || *a == '"'))
      q = *a;
    else if (*a == '$' && q != '\'' &&
             (a[1] == '?' || a[1] == '_' || isalpha((unsigned char)a[1]))) {
      char num[32];
      const char *value;
      if (*++a == '?') {
        snprintf(num, sizeof num, "%d", status);
        value = num;
      } else {
        char *start = a;
        while (isalnum((unsigned char)a[1]) || a[1] == '_')
          a++;
        char end = a[1];
        a[1] = 0;
        value = getenv(start);
        a[1] = end;
      }
      if (value) {
        size_t len = strlen(value);
        if (len > SIZE_MAX - cap) {
          free(out);
          errno = ENOMEM;
          return NULL;
        }
        cap += len;
        char *tmp = realloc(out, cap);
        if (!tmp) {
          free(out);
          return NULL;
        }
        out = tmp;
        memcpy(out + n, value, len);
        n += len;
      }
    } else
      out[n++] = *a;
  }
  out[n] = 0;
  return out;
}
