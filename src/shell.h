#pragma once
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
char **lex(char *line);
void release(char **v);
extern int status, done;
int run(char **v);

#include <fcntl.h>
#include <signal.h>
typedef struct {
  int fd, flags;
  char *path;
} Redirect;
typedef struct {
  char *op;
  char **argv;
  size_t argc, nr;
  Redirect *red;
} Command;
int execute(Command *cmd, size_t count);
char *expand(char *s);

#include <stdint.h>
int valid_name(const char *s);
