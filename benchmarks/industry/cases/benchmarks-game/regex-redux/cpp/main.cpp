#include <iostream>
#include <iterator>
#include <regex>
#include <string>
int main() {
    std::string input(std::istreambuf_iterator<char>(std::cin), {});
    auto initial=input.size();
    std::string dna=std::regex_replace(input,std::regex(">[^\n]*\n|\n"),"");
    auto clean=dna.size();
    for(std::string pattern:{"agggtaaa|tttaccct","[cgt]gggtaaa|tttaccc[acg]","a[act]ggtaaa|tttacc[agt]t","ag[act]gtaaa|tttac[agt]ct","agg[act]taaa|ttta[agt]cct","aggg[acg]aaa|ttt[cgt]ccct","agggt[cgt]aa|tt[acg]accct","agggta[cgt]a|t[acg]taccct","agggtaa[cgt]|[acg]ttaccct"}) {
        std::regex expression(pattern);
        auto count=std::distance(std::sregex_iterator(dna.begin(),dna.end(),expression),std::sregex_iterator());
        std::cout<<pattern<<' '<<count<<'\n';
    }
    for(auto [pattern,replacement]:std::initializer_list<std::pair<const char*,const char*>>{
            {"tHa[Nt]","<4>"},{"aND|caN|Ha[DS]|WaS","<3>"},{"a[NSt]|BY","<2>"},{"<[^>]*>","|"},{"\\|[^|][^|]*\\|","-"}})
        dna=std::regex_replace(dna,std::regex(pattern),replacement);
    std::cout<<'\n'<<initial<<'\n'<<clean<<'\n'<<dna.size()<<'\n';
}
