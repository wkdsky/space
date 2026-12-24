#include "MarsMix.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
using namespace MarsMix;
int main(){
    std::ifstream file("Masks.m2",std::ios::binary);
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)),{});
    Paths lines;
    for(int f=0;f<9;f++)for(int i=0;i<19;i++)
        if(!LoadMask(bytes.data(),bytes.size(),f,i?i+8:f,lines))return 1;
    if(LoadMask(bytes.data(),bytes.size()/2,0,0,lines))return 2;
    auto dump=[](const auto& a,int m){for(auto x:a)std::cout<<std::lround(x*m)<<' ';};
    for(U s=0;s<32;s++){
        auto seed=s?U(s*2654435761u):0xa707u;
        Generator gen(seed);Puzzle p{};
        if(gen.Make(0,p))return 3;
        for(U round=1;round<=244;round++){
            if(!gen.Make(round,p))return 4;
            for(auto& t:p){
                if(!Check(t,t.goal)||Check(t,t.start))return 5;
                auto other=Alternate(t);
                if(Check(t,other))return 6;
                for(int k=1;k<4;k++){
                    auto p=Project(t,k,other);
                    if(std::abs(p.scale-1)>.001 || other[k]<0 || other[k]>270)return 7;
                }
                dump(other,10);dump(t.ids,1);dump(t.order,1);dump(t.goal,10);dump(t.start,10);
                std::cout<<std::lround(t.tilt*10)<<' ';
                for(int i=1;i<=3;i++){
                    const auto q=Project(t,i,t.start);
                    std::cout<<std::lround(q.deg*10)<<' '<<std::lround(q.scale*1000000)<<' ';
                }
                std::cout<<'\n';
            }
        }
    }
    return 0;
}
