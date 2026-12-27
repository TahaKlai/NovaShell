#include "shell.h"
static int builtin(char **v) {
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
int run(char **v) {
  int rc = builtin(v);
  if (rc >= 0)
    return rc;
  fflush(NULL);
  pid_t pid = fork();
  if (pid < 0) {
    perror("fork");
    return 1;
  }
  if (!pid) {
    execvp(*v, v);
    int code = errno == ENOENT ? 127 : 126;
    perror(*v);
    _exit(code);
  }
  int st;
  while (waitpid(pid, &st, 0) < 0)
    if (errno != EINTR) {
      perror("wait");
      return 1;
    }
  return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}
