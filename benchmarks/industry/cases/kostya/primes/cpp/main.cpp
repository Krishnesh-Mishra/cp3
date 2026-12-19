#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
std::vector<int> sieve(int limit){
    std::vector<unsigned char> mark(limit+1);
    for(int x=1;x*x<limit;++x)for(int y=1;y*y<limit;++y){
        int xx=x*x,yy=y*y,n=4*xx+yy;
        if(n<=limit&&(n%12==1||n%12==5))mark[n]^=1;
        n=3*xx+yy;if(n<=limit&&n%12==7)mark[n]^=1;
        n=3*xx-yy;if(x>y&&n<=limit&&n%12==11)mark[n]^=1;
    }
    for(int p=5;p*p<limit;++p)if(mark[p])for(int n=p*p;n<limit;n+=p*p)mark[n]=0;
    std::vector<int> primes{2,3};for(int p=5;p<=limit;++p)if(mark[p])primes.push_back(p);return primes;
}
struct Node{std::array<int,10> edges{};int value=0;};
std::vector<int> find(int limit,int prefix){
    std::vector<Node> trie(1);
    for(int p:sieve(limit)){int at=0;for(char digit:std::to_string(p)){int d=digit-'0',child=trie[at].edges[d];if(child==0){child=trie.size();trie[at].edges[d]=child;trie.emplace_back();}at=child;}trie[at].value=p;}
    int at=0;for(char d:std::to_string(prefix)){at=trie[at].edges[d-'0'];if(!at)return {};}
    std::vector<int> queue{at},out;for(size_t head=0;head<queue.size();++head){const auto& node=trie[queue[head]];if(node.value)out.push_back(node.value);for(int child:node.edges)if(child)queue.push_back(child);}return out;
}
int main(int argc,char** argv){
    if(argc!=3||find(100,2)!=std::vector<int>{2,23,29})return 1;
    bool phase=std::getenv("CP3_KOSTYA_PHASE");if(phase)std::cerr<<"@@kostya:start\n";
    auto hits=find(std::stoi(argv[1]),std::stoi(argv[2]));if(phase)std::cerr<<"@@kostya:stop\n";
    std::cout<<'[';for(size_t i=0;i<hits.size();++i){if(i)std::cout<<", ";std::cout<<hits[i];}std::cout<<"]\n";
}
