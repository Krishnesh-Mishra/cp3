#include "../../../../../../scripts/benchmarks/industry/tcp.hpp"
#include <iostream>
#include <string>
#include <vector>

struct Connection { SocketHandle fd; std::string input,output; };
std::string response(const std::string& header){
    auto line=header.substr(0,header.find("\r\n"));auto first=line.find(' '),second=line.find(' ',first+1);
    std::string method=line.substr(0,first),path=line.substr(first+1,second-first-1);
    path=path.substr(0,path.find('?'));
    std::string status="404 Not Found",body="not found";
    if(method=="GET"&&path=="/healthz"){status="200 OK";body="ok";}
    if(method=="GET"&&path=="/plaintext"){status="200 OK";body="hello, world!";}
    return "HTTP/1.1 "+status+"\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;
}
int main(int argc,char** argv){
    if(argc!=2)return 1;SocketRuntime runtime;int port=std::stoi(argv[1]);SocketHandle listener=socket(AF_INET,SOCK_STREAM,0);
    if(listener==invalid_socket)return 1;socket_reuse(listener);
    sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(port);inet_pton(AF_INET,"127.0.0.1",&addr.sin_addr);
    if(bind(listener,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))||listen(listener,128))return 1;
    socket_nonblocking(listener);std::vector<Connection> connections;
    std::cout<<"READY "<<port<<std::endl;
    while(true){
        std::vector<SocketPoll> pollers{{listener,POLLIN,0}};
        for(const auto& c:connections)pollers.push_back({c.fd,short(POLLIN|(c.output.empty()?0:POLLOUT)),0});
        if(socket_poll(pollers.data(),pollers.size())<0){if(socket_interrupted())continue;return 1;}
        for(size_t i=connections.size();i>0;--i){
            auto& c=connections[i-1];short events=pollers[i].revents;bool closed=events&(POLLERR|POLLNVAL);
            if(events&POLLIN){
                char buffer[8192];auto n=socket_receive(c.fd,buffer,sizeof(buffer));
                if(n<=0){if(n==0||!socket_would_block())closed=true;}else{
                    c.input.append(buffer,n);size_t end;
                    while((end=c.input.find("\r\n\r\n"))!=std::string::npos){
                        c.output+=response(c.input.substr(0,end+4));c.input.erase(0,end+4);
                    }
                }
            }
            if(!c.output.empty()&&!closed){
                auto sent=socket_send(c.fd,c.output.data(),c.output.size());
                if(sent>0)c.output.erase(0,sent);else if(!socket_would_block())closed=true;
            }
            if((events&POLLHUP)||closed){socket_close(c.fd);connections.erase(connections.begin()+i-1);}
        }
        if(pollers[0].revents&POLLIN){while(true){SocketHandle fd=accept(listener,nullptr,nullptr);if(fd==invalid_socket)break;socket_nonblocking(fd);connections.push_back({fd,{},{}});}}
    }
}
