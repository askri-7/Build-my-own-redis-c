#ifndef DICT_H
#define DICT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>


typedef struct dictEntry {
     char * key ;
	 char * value ;
     int64_t expired_at ;
	 struct dictEntry *next ;
}dictEntry;


typedef struct dict {
     dictEntry **buckets ;
	 unsigned long size ;
	 unsigned long used ;
}dict;


void dictInit(void);
uint64_t dictGenHash(const char *key) ;
void dictFreeEntry(dictEntry *e);
dictEntry *dictFind(const char *key);
void dictAdd(const char *key, const char *value,int64_t expired_at );
#endif