#include "shell.h"
static int builtin(char **v) {
  int exporting = !strcmp(*v, "export");
  if (exporting || !strcmp(*v, "unset")) {
    if (!v[1]) {
      fprintf(stderr, "%s: missing operand\n", *v);
      return 2;
    }
    for (size_t i = 1; v[i]; i++) {
      char *eq = exporting ? strchr(v[i], '=') : NULL;
      if (eq)
        *eq = 0;
      if ((exporting && !eq) || !valid_name(v[i])) {
        fprintf(stderr, "%s: invalid operand\n", *v);
        return 2;
      }
      if (eq ? setenv(v[i], eq + 1, 1) : unsetenv(v[i])) {
        perror(*v);
        return 1;
      }
    }
    return 0;
  }
  if (!strcmp(*v, "cd")) {
    const char *path = v[1] ? v[1] : getenv("HOME");
    if (!path) {
      fprintf(stderr, "HOME unset\n");
      return 1;
    }
    if (chdir(path)) {
      perror("cd");
      return 1;
    }
    return 0;
  }
  if (!strcmp(*v, "pwd")) {
    char *p = getcwd(NULL, 0);
    if (!p) {
      perror("pwd");
      return 1;
    }
    puts(p);
    free(p);
    return 0;
  }
  if (!strcmp(*v, "exit")) {
    done = 1;
    return v[1] ? strtol(v[1], NULL, 10) & 255 : status;
  }
  return -1;
}

static int redirect(Command *c, int *saved) {
  for (size_t i = 0; i < c->nr; i++) {
    Redirect d = c->red[i];
    if (saved && saved[d.fd] < 0 && (saved[d.fd] = dup(d.fd)) < 0) {
      perror("dup");
      return 1;
    }
    int f = open(d.path, d.flags, 0666);
    if (f < 0) {
      perror(d.path);
      return 1;
    }
    int rc = dup2(f, d.fd);
    close(f);
    if (rc < 0) {
      perror("dup2");
      return 1;
    }
  }
  return 0;
}
static int parent(Command *c) {
  int saved[] = {-1, -1, -1};
  fflush(NULL);
  int rc = redirect(c, saved) ? 1 : builtin(c->argv);
  fflush(NULL);
  for (int i = 0; i < 3; i++)
    if (saved[i] >= 0) {
      if (dup2(saved[i], i) < 0) {
        perror("restore");
        rc = 1;
      }
      close(saved[i]);
    }
  return rc;
}
static void drop(int fd) {
  if (fd >= 0)
    close(fd);
}
static void child(Command *c, int prev, int p[]) {
  if ((prev >= 0 && dup2(prev, 0) < 0) || (p[1] >= 0 && dup2(p[1], 1) < 0)) {
    perror("dup2");
    _exit(1);
  }
  drop(prev);
  drop(p[0]);
  drop(p[1]);
  if (redirect(c, NULL))
    _exit(1);
  char **v = c->argv;
  int rc = builtin(v);
  if (rc >= 0) {
    fflush(NULL);
    _exit(rc);
  }
  execvp(*v, v);
  int code = errno == ENOENT ? 127 : 126;
  perror(*v);
  _exit(code);
}
int execute(Command *cmd, size_t count) {
  char *name = cmd->argv[0];
  if (count == 1 &&
      (!strcmp(name, "export") || !strcmp(name, "unset") ||
       !strcmp(name, "cd") || !strcmp(name, "pwd") || !strcmp(name, "exit")))
    return parent(cmd);
  pid_t *ids = calloc(count, sizeof *ids);
  if (!ids) {
    perror("calloc");
    return 1;
  }
  int prev = -1, rc = 1;
  fflush(NULL);
  size_t n = 0;
  for (; n < count; n++) {
    int p[] = {-1, -1};
    if (n + 1 < count && pipe(p) < 0) {
      perror("pipe");
      break;
    }
    pid_t pid = fork();
    if (!pid)
      child(&cmd[n], prev, p);
    drop(p[1]);
    if (pid < 0) {
      perror("fork");
      drop(p[0]);
      break;
    }
    ids[n] = pid;
    drop(prev);
    prev = p[0];
  }
  drop(prev);
  if (n < count)
    for (size_t i = 0; i < n; i++)
      kill(ids[i], SIGKILL);
  for (size_t i = 0; i < n; i++) {
    int st;
    pid_t w;
    do {
      w = waitpid(ids[i], &st, 0);
    } while (w < 0 && errno == EINTR);
    if (w < 0)
      perror("wait");
    else if (i + 1 == count)
      rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
  }
  free(ids);
  return rc;
}
