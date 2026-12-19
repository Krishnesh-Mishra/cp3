#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int interpret(const std::string& text,bool quiet){
    std::vector<char> op;std::vector<int> target,stack;
    for(char c:text)if(std::string("+-<>.[]").find(c)!=std::string::npos){
        int at=op.size();op.push_back(c);target.push_back(0);
        if(c=='[')stack.push_back(at);
        if(c==']'){if(stack.empty())throw std::runtime_error("unmatched bracket");int start=stack.back();stack.pop_back();target[start]=at;target[at]=start;}
    }
    if(!stack.empty())throw std::runtime_error("unmatched bracket");
    std::vector<int> cells(1,0);int pos=0,s1=0,s2=0;
    for(int pc=0;pc<static_cast<int>(op.size());++pc)switch(op[pc]){
        case '+':++cells[pos];break;case '-':--cells[pos];break;
        case '>':if(++pos==static_cast<int>(cells.size()))cells.resize(cells.size()*2);break;
        case '<':if(pos==0)throw std::runtime_error("negative tape");--pos;break;
        case '.':if(quiet){s1=(s1+cells[pos])%255;s2=(s2+s1)%255;}else std::cout.put(static_cast<char>(cells[pos]&255));break;
        case '[':if(cells[pos]<=0)pc=target[pc];break;
        case ']':if(cells[pos]>0)pc=target[pc];break;
    }
    return s2*256+s1;
}
int main(int argc,char** argv){
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if(argc!=2||interpret("++[>++[>+++<-]<-]>>.",true)!=3084)return 1;
    std::ifstream file(argv[1]);std::string text(std::istreambuf_iterator<char>(file),{});
    bool quiet=std::getenv("QUIET"),phase=std::getenv("CP3_KOSTYA_PHASE");
    if(phase)std::cerr<<"@@kostya:start\n";
    int result=interpret(text,quiet);
    if(phase)std::cerr<<"@@kostya:stop\n";
    if(quiet)std::cout<<"Output checksum: "<<result<<'\n';
}
