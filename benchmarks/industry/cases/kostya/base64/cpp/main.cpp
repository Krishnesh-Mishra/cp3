#include <cstdint>
#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>

const std::string alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string encode(const std::string& input){
    std::string result;result.reserve((input.size()+2)/3*4);
    for(size_t i=0;i<input.size();i+=3){
        unsigned a=static_cast<unsigned char>(input[i]);
        unsigned b=i+1<input.size()?static_cast<unsigned char>(input[i+1]):0;
        unsigned c=i+2<input.size()?static_cast<unsigned char>(input[i+2]):0;
        result+=alphabet[a>>2];result+=alphabet[((a&3)<<4)|(b>>4)];
        result+=i+1<input.size()?alphabet[((b&15)<<2)|(c>>6)]:'=';
        result+=i+2<input.size()?alphabet[c&63]:'=';
    }
    return result;
}
std::string decode(const std::string& input){
    unsigned char table[256]{};for(size_t i=0;i<alphabet.size();i++)table[static_cast<unsigned char>(alphabet[i])]=i;
    std::string result;result.reserve(input.size()/4*3);
    for(size_t i=0;i<input.size();i+=4){
        unsigned a=table[static_cast<unsigned char>(input[i])],b=table[static_cast<unsigned char>(input[i+1])];
        unsigned c=table[static_cast<unsigned char>(input[i+2])],d=table[static_cast<unsigned char>(input[i+3])];
        result+=char((a<<2)|(b>>4));if(input[i+2]!='=')result+=char((b<<4)|(c>>2));
        if(input[i+3]!='=')result+=char((c<<6)|d);
    }
    return result;
}
int main(int argc,char** argv){
    if(argc!=3||encode("hello")!="aGVsbG8="||decode("d29ybGQ=")!="world")return 1;
    std::string input(std::stoull(argv[1]),'a'),encoded=encode(input),decoded=decode(encoded);
    size_t repeats=std::stoull(argv[2]);std::uint64_t enc=0,dec=0;
    bool phase=std::getenv("CP3_KOSTYA_PHASE");
    if(phase)std::cerr<<"@@kostya:start\n";
    for(size_t i=0;i<repeats;++i)enc+=encode(input).size();
    for(size_t i=0;i<repeats;++i)dec+=decode(encoded).size();
    if(phase)std::cerr<<"@@kostya:stop\n";
    std::cout<<"encode "<<input.substr(0,4)<<' '<<encoded.substr(0,4)<<' '<<enc
             <<"\ndecode "<<encoded.substr(0,4)<<' '<<decoded.substr(0,4)<<' '<<dec<<'\n';
}
