
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "dict.h"
#include "global.h"
void dictInit(void){
    table.size = START_DICT_SIZE;
    table.used = 0;
    table.buckets = calloc(table.size, sizeof(dictEntry *));
}

//djb2 hash function avoid collision 
uint64_t dictGenHash(const char *key) {
    uint64_t h = 5381;
    while(*key) h = h * 33 + (unsigned char)*key++;
    return h;
}

void dictFreeEntry(dictEntry *e){
    free(e->key);
    free(e->value);
    free(e);
}

dictEntry *dictFind(const char *key){
	int  index = (dictGenHash(key)%(table.size));	
	for(dictEntry *entry = table.buckets[index]; entry!=NULL; entry = entry-> next){ //iteration linked list 
		if(strcmp(entry->key, key)==0){
			return entry;
		}
		
	}
	return NULL;
}
void dictAdd(const char *key, const char *value,int64_t expired_at ){
	// set 
	// look if it exists first 
	dictEntry *e = dictFind(key);

	if(e){
		//swap
	    free(e->value);
		e->value = strdup(value);
		e->expired_at = expired_at; // copy the number
		return ;
	}
	else{
	// it doesnt exist so just append it 
	e = calloc(1, sizeof(dictEntry));
	e->key = strdup(key);
	e->value = strdup(value);
	e->expired_at = expired_at;
	unsigned long index = dictGenHash(e->key) % table.size;
	e->next = table.buckets[index];
	table.buckets[index]  = e ;
	table.used++;
	}

	return ;
}
