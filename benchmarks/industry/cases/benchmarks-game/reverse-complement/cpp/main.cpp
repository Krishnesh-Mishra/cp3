#include <array>
#include <iostream>
#include <string>
int main() {
    std::array<char,256> map{};
    std::string symbols="ACGTUMRWSYKVHDBNacgtumrwsykvhdbn", complements="TGCAAKYWSRMBDHVNTGCAAKYWSRMBDHVN";
    for(size_t i=0;i<symbols.size();++i) map[static_cast<unsigned char>(symbols[i])]=complements[i];
    std::string line,record;
    bool active=false;
    auto emit=[&] {
        int column=0;
        for(auto i=record.rbegin();i!=record.rend();++i) {
            std::cout.put(*i);
            if(++column==60) { std::cout.put('\n'); column=0; }
        }
        if(column) std::cout.put('\n');
        record.clear();
    };
    while(std::getline(std::cin,line)) {
        if(!line.empty()&&line.back()=='\r') line.pop_back();
        if(line.starts_with(">")) {
            if(active) emit();
            active=true; std::cout<<line<<'\n';
        } else {
            if(!active) return 1;
            for(unsigned char c:line) { if(!map[c]) return 1; record.push_back(map[c]); }
        }
    }
    if(active) emit();
}
