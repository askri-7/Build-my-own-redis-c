#ifndef GLOBALS_H
#define GLOBALS_H

#include "dict.h"

#define MAX_SIZE 256
#define MAX_EVENT 1024
#define MAX_ARGS 256
#define START_DICT_SIZE 8

extern const char *PONG;
extern const char *PING;
extern const char *OK;
extern const char *nil;
extern char *arguments[MAX_ARGS];
extern dict table;

#endif