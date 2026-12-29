#include "../../../../../../scripts/benchmarks/industry/tcp.hpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

struct Client {
    SocketHandle fd=invalid_socket;
    std::string pending;
    explicit Client(int port) {
        fd=socket(AF_INET,SOCK_STREAM,0);sockaddr_in address{};address.sin_family=AF_INET;
        address.sin_port=htons(port);inet_pton(AF_INET,"127.0.0.1",&address.sin_addr);
        if(fd==invalid_socket||connect(fd,reinterpret_cast<sockaddr*>(&address),sizeof(address))<0)throw std::runtime_error("connect failed");
    }
    ~Client(){if(fd!=invalid_socket)socket_close(fd);}
    void more(){char data[4096];auto n=socket_receive(fd,data,sizeof(data));if(n<=0)throw std::runtime_error("connection closed");pending.append(data,n);}
    std::string line(){size_t end;while((end=pending.find("\r\n"))==std::string::npos)more();auto value=pending.substr(0,end);pending.erase(0,end+2);return value;}
    std::string command(std::initializer_list<std::string> args){
        std::string request="*"+std::to_string(args.size())+"\r\n";
        for(const auto& arg:args)request+="$"+std::to_string(arg.size())+"\r\n"+arg+"\r\n";
        for(size_t sent=0;sent<request.size();){auto n=socket_send(fd,request.data()+sent,request.size()-sent);if(n<=0)throw std::runtime_error("send failed");sent+=n;}
        auto header=line();if(header[0]=='+')return header.substr(1);
        if(header[0]=='$'){size_t n=std::stoul(header.substr(1));while(pending.size()<n+2)more();if(pending.substr(n,2)!="\r\n")throw std::runtime_error("invalid bulk");auto result=pending.substr(0,n);pending.erase(0,n+2);return result;}
        throw std::runtime_error("unexpected response");
    }
};
int main(){SocketRuntime runtime;const char* port=std::getenv("CP3_MEMTIER_PORT");if(!port)return 1;Client client(std::stoi(port));
    std::string value="abcdefghijklmnopqrstuvwxyz012345";int sets=0,gets=0;
    for(int i=1;i<=64;++i){std::string key="cp3:memtier:"+std::to_string(i);if(client.command({"SET",key,value})!="OK")return 1;++sets;for(int j=0;j<3;++j){if(client.command({"GET",key})!=value)return 1;++gets;}}
    std::cout<<"sets="<<sets<<" gets="<<gets<<" verified="<<gets<<'\n';
}
