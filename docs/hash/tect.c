#include <stdint.h>

#include <stdio.h>

uint64_t dictGenHash(const char *key) {
    uint64_t h = 5381;
    while(*key) h = h * 33 + (unsigned char)*key++;
    return h;
}
char * key = "hello\0" ;

int main(){
    printf("%lld", dictGenHash(key));
    return 0;
}
