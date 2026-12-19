#include "simdjson.h"
#include <array>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace simdjson;
std::array<double,3> mean(padded_string& text){
    ondemand::parser parser;auto doc=parser.iterate(text);auto rows=doc["coordinates"].get_array();
    double x=0,y=0,z=0,n=0;
    for(auto row:rows){auto obj=row.get_object();x+=double(obj.find_field_unordered("x"));y+=double(obj.find_field_unordered("y"));z+=double(obj.find_field_unordered("z"));++n;}
    if(!n)throw std::runtime_error("empty coordinates");return {x/n,y/n,z/n};
}
int main(int argc,char** argv){
    if(argc!=2)return 1;
    auto small=padded_string(std::string(R"({"coordinates":[{"y":0.5,"x":2.0,"z":0.25}]})"));
    if(mean(small)!=std::array<double,3>{2.0,.5,.25})return 1;
    padded_string input=padded_string::load(argv[1]);bool phase=std::getenv("CP3_KOSTYA_PHASE");
    if(phase)std::cerr<<"@@kostya:start\n";auto v=mean(input);if(phase)std::cerr<<"@@kostya:stop\n";
    std::cout<<std::setprecision(17)<<v[0]<<' '<<v[1]<<' '<<v[2]<<'\n';
}
