#include <gmp.h>
#include <iostream>
#include <iomanip>
#include <string>
int main(int argc,char** argv) {
    if(argc!=2) return 1;
    unsigned count=std::stoul(argv[1]), printed=0,k=1;
    mpz_t q,r,t,work,quotient; mpz_inits(q,r,t,work,quotient,nullptr);
    mpz_set_ui(q,1); mpz_set_ui(t,1);
    std::string line;
    while(printed<count) {
        mpz_mul_ui(work,q,3); mpz_add(work,work,r); mpz_fdiv_q(quotient,work,t);
        long three=mpz_get_si(quotient);
        mpz_mul_ui(work,q,4); mpz_add(work,work,r); mpz_fdiv_q(quotient,work,t);
        long four=mpz_get_si(quotient);
        if(three==four) {
            mpz_submul_ui(r,t,three); mpz_mul_ui(r,r,10); mpz_mul_ui(q,q,10);
            line.push_back('0'+three); ++printed;
            if(printed%10==0||printed==count) {
                std::cout<<std::left<<std::setw(10)<<line<<"\t:"<<printed<<'\n'; line.clear();
            }
        } else {
            unsigned odd=2*k+1;
            mpz_mul_ui(work,q,2); mpz_add(r,r,work); mpz_mul_ui(r,r,odd);
            mpz_mul_ui(t,t,odd); mpz_mul_ui(q,q,k++);
        }
    }
    mpz_clears(q,r,t,work,quotient,nullptr);
}
