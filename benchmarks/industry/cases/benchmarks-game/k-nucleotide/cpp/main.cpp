#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>
using Key=std::uint64_t;
Key key(const std::string& dna,size_t p,size_t k) {
    Key value=0;
    for(size_t i=0;i<k;++i) {
        char c=std::toupper(static_cast<unsigned char>(dna[p+i]));
        value=value*4+(c=='C'?1:c=='G'?2:c=='T'?3:0);
    }
    return value;
}
auto counts(const std::string& dna,size_t k) {
    std::unordered_map<Key,std::int64_t> result;
    for(size_t frame=0;frame<k;++frame)
        for(size_t p=frame;p+k<=dna.size();p+=k) ++result[key(dna,p,k)];
    return result;
}
std::string text(Key v,size_t k) {
    std::string out(k,'A');
    for(size_t i=k;i>0;--i) { out[i-1]="ACGT"[v%4]; v>>=2; }
    return out;
}
int main() {
    std::string line,dna; bool active=false;
    while(std::getline(std::cin,line)) {
        if(!line.empty()&&line.back()=='\r') line.pop_back();
        if(line.starts_with(">")) {
            if(active) break;
            active=line==">THREE"||line.starts_with(">THREE ")||line.starts_with(">THREE\t");
        } else if(active) dna+=line;
    }
    for(size_t k:{1,2}) {
        auto map=counts(dna,k);
        std::vector<std::pair<Key,std::int64_t>> rows(map.begin(),map.end());
        std::sort(rows.begin(),rows.end(),[](auto a,auto b){return a.second==b.second?a.first<b.first:a.second>b.second;});
        for(auto [v,n]:rows) std::cout<<text(v,k)<<' '<<std::fixed<<std::setprecision(3)<<100.0*n/(dna.size()-k+1)<<'\n';
        std::cout<<'\n';
    }
    for(std::string fragment:{"GGT","GGTA","GGTATT","GGTATTTTAATT","GGTATTTTAATTTATAGT"}) {
        auto map=counts(dna,fragment.size());
        std::cout<<map[key(fragment,0,fragment.size())]<<'\t'<<fragment<<'\n';
    }
}
