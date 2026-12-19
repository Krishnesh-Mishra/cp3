#include "simdjson.h"
#include <cmath>
#include <cstdint>
#include <iostream>
using namespace simdjson;
int main(int argc,char** argv){
    if(argc!=2)return 1;
    padded_string input=padded_string::load(argv[1]);ondemand::parser parser;
    auto doc=parser.iterate(input);
    std::int64_t positions=0,longitude=0,latitude=0;
    for(auto feature:doc["features"].get_array()){
        auto geometry=feature["geometry"].get_object();
        for(auto ring:geometry.find_field_unordered("coordinates").get_array())
            for(auto position:ring.get_array()){
                double pair[2];int i=0;
                for(auto value:position.get_array()){if(i>=2)return 1;pair[i++]=double(value);}
                if(i!=2)return 1;
                longitude+=static_cast<std::int64_t>(std::trunc(pair[0]*10000));
                latitude+=static_cast<std::int64_t>(std::trunc(pair[1]*10000));++positions;
            }
    }
    std::cout<<positions<<'\n'<<longitude<<'\n'<<latitude<<'\n';
}
