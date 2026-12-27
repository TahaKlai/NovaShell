#include "shell.h"
static int builtin(char **v) {
  if (!strcmp(*v, "jobs") || !strcmp(*v, "fg") || !strcmp(*v, "bg"))
    return job_builtin(v);
  if (!strcmp(*v, "help")) {
    help();
    return 0;
  }
  if (!strcmp(*v, "history"))
    return show_history();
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
    if (v[1] && v[2]) {
      fprintf(stderr, "cd: too many arguments\n");
      return 2;
    }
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
    long code = status;
    if (v[1]) {
      char *end;
      errno = 0;
      code = strtol(v[1], &end, 10);
      if (errno || *end || end == v[1] || v[2]) {
        fprintf(stderr, "exit: expected one integer\n");
        return 2;
      }
    }
    done = 1;
    return (unsigned char)code;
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
int execute(Command *cmd, size_t count, int background) {
  char *name = cmd->argv[0];
  if (!background && count == 1 &&
      (!strcmp(name, "help") || !strcmp(name, "history") ||
       !strcmp(name, "jobs") || !strcmp(name, "fg") || !strcmp(name, "bg") ||
       !strcmp(name, "export") || !strcmp(name, "unset") ||
       !strcmp(name, "cd") || !strcmp(name, "pwd") || !strcmp(name, "exit")))
    return parent(cmd);
  Job *j = calloc(1, sizeof *j + count * sizeof(Process));
  if (!j || !(j->name = strdup(name))) {
    free(j);
    perror("allocate job");
    return 1;
  }
  j->count = count;
  // No child touches the terminal before the entire group is ready.
  int gate[2];
  if (pipe(gate) < 0) {
    perror("pipe");
    abort_job(j);
    return 1;
  }
  int prev = -1;
  fflush(NULL);
  size_t n = 0;
  for (; n < count; n++) {
    int p[] = {-1, -1};
    if (n + 1 < count && pipe(p) < 0) {
      perror("pipe");
      break;
    }
    pid_t pid = fork();
    if (!pid) {
      close(gate[1]);
      if (setpgid(0, j->group) < 0) {
        perror("setpgid");
        _exit(1);
      }
      reset_child();
      char unused;
      while (read(gate[0], &unused, 1) < 0 && errno == EINTR) {
      }
      close(gate[0]);
      if (background && !n && !isatty(0)) {
        int nullfd = open("/dev/null", O_RDONLY);
        if (nullfd < 0 || dup2(nullfd, 0) < 0)
          _exit(1);
        close(nullfd);
      }
      child(&cmd[n], prev, p);
    }
    if (pid < 0) {
      perror("fork");
      drop(p[1]);
      drop(p[0]);
      break;
    }
    drop(p[1]);
    if (!n)
      j->group = pid;
    j->proc[n].pid = pid;
    j->alive++;
    drop(prev);
    prev = p[0];
    if (setpgid(pid, j->group) < 0) {
      perror("setpgid");
      break;
    }
  }
  drop(prev);
  close(gate[0]);
  if (n < count) {
    abort_job(j);
    close(gate[1]);
    return 1;
  }
  return launch(j, gate[1], background);
}
