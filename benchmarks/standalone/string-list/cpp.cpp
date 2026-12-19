#include "words.h"
#include <cstdio>
int main(){
{ const char* a[]={"","café","green","head\000tail"}; unsigned out=0; for(unsigned i=0;i<4096;++i) out=(out*31u+words_hash(a,4)+i)%1000003u; std::printf("short %u\n",out); }
{ const char* a[]={"","éééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééé","woodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwood","head\000tailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtail"}; unsigned out=0; for(unsigned i=0;i<4096;++i) out=(out*31u+words_hash(a,4)+i)%1000003u; std::printf("long %u\n",out); }
}
