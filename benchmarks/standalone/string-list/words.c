#include "words.h"
unsigned words_hash(const char *const *words, size_t count) {
    unsigned h=17;
    for(size_t i=0;i<count;++i) {
        const unsigned char *p=(const unsigned char*)words[i];
        while(*p) h=(h*131u+*p++)%1000003u;
        h=(h*131u+257u)%1000003u;
    }
    return h;
}
