#include <iostream>
#include <string>
#include <vector>
const std::string alu = "GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA";
int seed=42;
double draw() { seed=(seed*3877+29573)%139968; return seed/139968.0; }
void sequence(long long n, const std::string& alphabet, std::vector<double> weights) {
    for (size_t i=1;i<weights.size();++i) weights[i]+=weights[i-1];
    std::string line;
    for (long long i=0;i<n;++i) {
        double value=draw(); size_t j=0;
        while(j+1<weights.size() && value>=weights[j]) ++j;
        line.push_back(alphabet[j]);
        if(line.size()==60) { std::cout<<line<<'\n'; line.clear(); }
    }
    if(!line.empty()) std::cout<<line<<'\n';
}
int main(int argc,char** argv) {
    if(argc!=2) return 1;
    long long n=std::stoll(argv[1]);
    std::cout<<">ONE Homo sapiens alu\n";
    std::string line;
    for(long long i=0;i<2*n;++i) {
        line.push_back(alu[i%alu.size()]);
        if(line.size()==60) { std::cout<<line<<'\n'; line.clear(); }
    }
    if(!line.empty()) std::cout<<line<<'\n';
    std::cout<<">TWO IUB ambiguity codes\n";
    sequence(3*n,"acgtBDHKMNRSVWY",{.27,.12,.12,.27,.02,.02,.02,.02,.02,.02,.02,.02,.02,.02,.02});
    std::cout<<">THREE Homo sapiens frequency\n";
    sequence(5*n,"acgt",{.3029549426680,.1979883004921,.1975473066391,.3015094502008});
}
