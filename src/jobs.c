#include "shell.h"
#include <sys/select.h>
#include <termios.h>
static int tty = -1;
static pid_t shell_group;
static struct termios original;
static sigset_t mask;
static volatile sig_atomic_t interrupted;
static Job *list;
static int serial;
static void notify(int sig) {
  if (sig == SIGINT)
    interrupted = 1;
}
static void handler(int sig, void (*fn)(int)) {
  struct sigaction sa = {0};
  sa.sa_handler = fn;
  sigemptyset(&sa.sa_mask);
  if (sigaction(sig, &sa, NULL) < 0) {
    perror("sigaction");
    exit(1);
  }
}
static int terminal(pid_t group) {
  if (tty < 0)
    return 0;
  int rc;
  do {
    rc = tcsetpgrp(tty, group);
  } while (rc < 0 && errno == EINTR);
  if (rc < 0)
    perror("tcsetpgrp");
  return rc;
}
static void restore(void) {
  if (tty >= 0) {
    terminal(shell_group);
    if (tcsetattr(tty, TCSADRAIN, &original) < 0)
      perror("tcsetattr");
  }
}
void init_jobs(void) {
  shell_group = getpid();
  setvbuf(stdin, NULL, _IONBF, 0);
  if (isatty(0)) {
    tty = fcntl(0, F_DUPFD_CLOEXEC, 3);
    if (tty < 0 || tcgetattr(tty, &original) < 0) {
      perror("terminal");
      exit(1);
    }
    handler(SIGTTIN, SIG_DFL);
    while (tcgetpgrp(tty) != getpgrp()) {
      if (tcgetpgrp(tty) < 0 || kill(0, SIGTTIN) < 0) {
        perror("foreground");
        exit(1);
      }
    }
    handler(SIGTTOU, SIG_IGN);
    handler(SIGTTIN, SIG_IGN);
    handler(SIGTSTP, SIG_IGN);
    handler(SIGQUIT, SIG_IGN);
    handler(SIGINT, notify);
    shell_group = getpid();
    if (getpgrp() != shell_group && setpgid(0, 0) < 0) {
      perror("setpgid");
      exit(1);
    }
    if (terminal(shell_group) < 0)
      exit(1);
  }
  handler(SIGCHLD, notify);
  sigset_t block;
  sigemptyset(&block);
  sigaddset(&block, SIGCHLD);
  if (tty >= 0)
    sigaddset(&block, SIGINT);
  sigprocmask(SIG_BLOCK, &block, &mask);
  sigdelset(&mask, SIGCHLD);
  if (tty >= 0)
    sigdelset(&mask, SIGINT);
}
void reset_child(void) {
  int signals[] = {SIGINT,  SIGQUIT, SIGTSTP, SIGTTIN,
                   SIGTTOU, SIGCHLD, SIGPIPE};
  for (size_t i = 0; i < sizeof signals / sizeof *signals; i++)
    handler(signals[i], SIG_DFL);
  sigprocmask(SIG_SETMASK, &mask, NULL);
  if (tty >= 0)
    close(tty);
}
static void discard(Job *j) {
  Job **link = &list;
  while (*link && *link != j)
    link = &(*link)->next;
  if (*link)
    *link = j->next;
  free(j->name);
  free(j);
}
static void update(Job *j, pid_t pid, int st) {
  for (size_t i = 0; i < j->count; i++) {
    Process *p = &j->proc[i];
    if (p->pid != pid)
      continue;
    j->stopped -= p->stopped;
    p->stopped = WIFSTOPPED(st);
    j->stopped += p->stopped;
    if (p->stopped)
      j->stop_signal = WSTOPSIG(st);
    if (WIFEXITED(st) || WIFSIGNALED(st)) {
      p->pid = 0;
      j->alive--;
      if (i + 1 == j->count)
        j->result = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
    }
    break;
  }
}
static void reap(void) {
  int st;
  pid_t pid;
  while ((pid = waitpid(-1, &st, WNOHANG | WUNTRACED | WCONTINUED)) > 0) {
    for (Job *j = list; j; j = j->next) {
      update(j, pid, st);
      if (!j->alive) {
        discard(j);
        break;
      }
    }
  }
}
// Atomically unblock notifications only while idle.
int ready(void) {
  for (;;) {
    reap();
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(0, &fds);
    int r = pselect(1, &fds, NULL, NULL, NULL, &mask);
    if (interrupted) {
      interrupted = 0;
      putchar('\n');
      status = 130;
      return 0;
    }
    if (r > 0)
      return 1;
    if (r < 0 && errno != EINTR) {
      perror("pselect");
      done = 1;
      return 0;
    }
  }
}
static int resume(Job *j) {
  if (kill(-j->group, SIGCONT) < 0) {
    perror("SIGCONT");
    return 1;
  }
  for (size_t i = 0; i < j->count; i++)
    j->proc[i].stopped = 0;
  j->stopped = 0;
  return 0;
}
static void show(Job *j) {
  printf("[%d] %s %s\n", j->id, j->alive == j->stopped ? "Stopped" : "Running",
         j->name);
}
static void track(Job *j) {
  if (!j->id) {
    j->id = ++serial;
    j->next = list;
    list = j;
  }
  show(j);
  fflush(stdout);
}
static int foreground(Job *j) {
  while (j->alive > j->stopped) {
    int st;
    pid_t pid = waitpid(-j->group, &st, WUNTRACED | WCONTINUED);
    if (pid < 0) {
      if (errno == EINTR)
        continue;
      perror("waitpid");
      restore();
      discard(j);
      return 1;
    }
    update(j, pid, st);
  }
  if (tty >= 0 && j->alive)
    j->modes = tcgetattr(tty, &j->settings) == 0;
  restore();
  if (tty >= 0 && (j->alive || j->result >= 128))
    putchar('\n');
  if (j->alive) {
    track(j);
    return 128 + j->stop_signal;
  }
  int rc = j->result;
  discard(j);
  return rc;
}
int job_builtin(char **v) {
  if (getpid() != shell_group) {
    fprintf(stderr, "jobs require parent\n");
    return 1;
  }
  reap();
  if (!strcmp(*v, "jobs")) {
    for (Job *j = list; j; j = j->next)
      show(j);
    return 0;
  }
  Job *j = list;
  if (v[1]) {
    char *arg = v[1] + (v[1][0] == '%'), *end;
    long id = strtol(arg, &end, 10);
    while (j && (*end || j->id != id))
      j = j->next;
  }
  if (!j) {
    fprintf(stderr, "%s: no such job\n", *v);
    return 1;
  }
  if (!strcmp(*v, "bg")) {
    if (resume(j))
      return 1;
    show(j);
    return 0;
  }
  if (terminal(j->group) < 0) {
    restore();
    return 1;
  }
  if (j->modes)
    tcsetattr(tty, TCSADRAIN, &j->settings);
  if (resume(j)) {
    restore();
    return 1;
  }
  return foreground(j);
}
int launch(Job *j, int gate, int background) {
  if (background) {
    close(gate);
    track(j);
    return 0;
  }
  if (terminal(j->group) < 0) {
    close(gate);
    abort_job(j);
    return 1;
  }
  close(gate);
  return foreground(j);
}
void abort_job(Job *j) {
  for (size_t i = 0; i < j->alive; i++)
    kill(j->proc[i].pid, SIGKILL);
  for (size_t i = 0; i < j->alive; i++)
    while (waitpid(j->proc[i].pid, NULL, 0) < 0 && errno == EINTR) {
    }
  restore();
  discard(j);
}
void finish_jobs(void) {
  reap();
  while (list) {
    Job *j = list;
    if (tty >= 0) {
      kill(-j->group, SIGHUP);
      kill(-j->group, SIGCONT);
    }
    discard(j);
  }
  restore();
  if (tty >= 0)
    close(tty);
}
