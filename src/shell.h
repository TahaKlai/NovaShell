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
