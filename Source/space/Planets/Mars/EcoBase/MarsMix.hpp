#pragma once
// ARES 07 M2. Portable C++17. No engine headers, platform entropy or exceptions.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
namespace MarsMix {
using U=std::uint32_t;
using Trio=std::array<int,3>;
using Row=std::array<Trio,3>;
using Deck=std::array<Row,243>;
using Values=std::array<double,4>;
struct Tube { Trio ids{},order{}; Values goal{},start{}; int turn=0;double tilt=0; };
using Puzzle=std::array<Tube,3>;
struct Rng {
    U x;
    double Next(){
        x=x*1664525u+1013904223u;
        U y=x;
        y=(y^(y>>16))*0x7feb352du;
        y=(y^(y>>15))*0x846ca68bu;
        return double(y^(y>>16))/4294967296.0;
    }
    int Pick(int lo,int hi){return lo+int(Next()*(hi-lo+1));}
    template<class A> void Shuffle(A& a){
        for(int i=int(a.size())-1;i>0;--i){int j=Pick(0,i);std::swap(a[i],a[j]);}
    }
};
inline U Bits(const Trio& t){
    return (1u<<t[0])|(1u<<t[1])|(1u<<t[2]);
}
inline Deck BuildDeck(U seed){
    Rng r{seed^0x71c39d2bu};
    using Nine=std::array<int,9>;
    const Nine base{0,1,2,3,4,5,6,7,8};
    std::array<Nine,3> maps{};
    for(int i=0;i<3;i++){
        maps[i]=base;r.Shuffle(maps[i]);
        for(int& id:maps[i])id+=9*i;
    }
    Deck d{};
    for(int attempt=0;attempt<=8;attempt++){
        int count=0;U first=0,last=0;
        for(int b=0;b<81;b++){
            int u=b/9,v=(b%9-u+9)%9;
            std::array<Trio,9> table{};
            for(int k=0;k<9;k++)table[k]={maps[0][k],maps[1][(k+u)%9],maps[2][(k+v)%9]};
            Nine order=base;
            if(attempt<8){
                auto choices=base;r.Shuffle(choices);
                Nine rest{},tail{};int h=0,n=0,f=0;
                for(int k:choices){
                    if(h<3 && !(Bits(table[k])&last))order[h++]=k;
                    else rest[n++]=k;
                }
                for(int j=0;j<n;j++){
                    int k=rest[j];
                    if(b==80 && f<3 && !(Bits(table[k])&first))tail[f++]=k;
                    else order[h++]=k;
                }
                if(b==80 && f!=3)break;
                for(int j=0;j<f;j++)order[h++]=tail[j];
            }
            for(int j=0;j<9;j+=3){
                Row row{table[order[j]],table[order[j+1]],table[order[j+2]]};
                d[count++]=row;last=Bits(row[0])|Bits(row[1])|Bits(row[2]);
                if(count==1)first=last;
            }
        }
        if(count==243)return d;
    }
    return d; // Identity-order pass always completes.
}
inline double Cam(double degrees){return std::pow(1.075,degrees/180.0);}
inline double Tenth(double x){return std::round(x*10)/10.0;}
inline Values Alternate(const Tube& t){
    Values v=t.goal;
    v[0]=Tenth(1054-(1054-v[0])*Cam(t.turn));
    for(int j=1;j<=3;j++)v[j]=Tenth(v[j]+t.turn);
    return v;
}
class Generator {
    U seed_;
    Deck deck_;
public:
    explicit Generator(U seed):seed_(seed),deck_(BuildDeck(seed)){}
    bool Make(U round,Puzzle& out)const{
        if(!round)return false;
        Rng r{seed_^(round*0x9e3779b9u)};
        auto sets=deck_[(round-1)%243];r.Shuffle(sets);
        for(int i=0;i<3;i++){
            Tube& t=out[i];t.ids=sets[i];t.order=t.ids;r.Shuffle(t.order);
            constexpr int periods[]={90,180,120,60,90,90,180,90,90};
            int period=periods[t.ids[0]];
            t.turn=(r.Next()<.5?-1:1)*period;
            int minLamp=period==60?1220:period==90?1330:period==120?1440:1630;
            double high=r.Pick(minLamp,1740)/10.0;
            t.goal[0]=t.turn>0?high:Tenth(1054-(1054-high)*Cam(period));
            for(int j=1;j<=3;j++)t.goal[j]=(r.Pick(100,(260-period)*10)+(t.turn<0?period*10:0))/10.0;
            const Values other=Alternate(t);
            const int bias=r.Pick(-70,70);
            const auto& lead=bias>0?t.goal:other;
            t.start[0]=Tenth(lead[0]+(lead[0]>135?-1:1)*(6.8+std::abs(bias)/10.0));
            const int closeSlot=r.Pick(1,3);
            for(int j=1;j<=3;j++){
                double a=t.goal[j];
                int sign=a<100?1:(a>170?-1:(r.Next()<.5?-1:1));
                const double init=j==closeSlot?lead[j]+r.Pick(40,120)/10.0*(lead[j]>135?-1:1):a+sign*r.Pick(315,960)/10.0;
                t.start[j]=Tenth(init);
            }
            t.tilt=r.Pick(-380,380)/10.0;
        }
        return true;
    }
};
inline double Mag(int slot,double angle,double lamp){
    constexpr double z[]={0,350,589,825};
    if(slot<1||slot>3)return 0;
    return (1054-lamp)/(1054-(1054-z[slot])*Cam(angle-135)-lamp);
}
struct Transform { double deg=0,scale=0; };
inline Transform Project(const Tube& t,int i,const Values& p,bool glass=false){
    if(i<1||i>3)return {};
    return {t.tilt+p[i]-t.goal[i],(glass?1:Mag(i,p[i],p[0]))/Mag(i,t.goal[i],t.goal[0])};
}
inline bool Check(const Tube& t,const Values& p){
    for(int i=0;i<4;i++){
        if(!std::isfinite(p[i])||p[i]<(i?0:90)||p[i]>(i?270:180))return false;
        if(i && std::abs(p[i]-t.goal[i])>1.7+1e-9)return false;
        int j=i?i:1;
        if(std::abs(Mag(j,i?p[i]:t.goal[1],p[0])/Mag(j,t.goal[j],t.goal[0])-1)>.019+1e-9)return false;
    }
    return true;
}
struct Point { float x,y; };
using Path=std::vector<Point>;
using Paths=std::vector<Path>;
// Read a single plate from Masks.m2; keep it in memory until the next puzzle.
// 'radius' is a cell-centre culling distance in unrotated template units.
inline bool LoadMask(const std::uint8_t* bytes,std::size_t size,int frame,int motif,Paths& dst,float radius=650.f){
    if(!bytes||size<696||std::memcmp(bytes,"ARM2",4)!=0||frame<0||frame>8||
       motif<0||motif>26||(motif<9&&motif!=frame)||!std::isfinite(radius)||radius<=0)return false;
    auto word=[bytes](std::size_t i){
        return U(bytes[i])|(U(bytes[i+1])<<8)|(U(bytes[i+2])<<16)|(U(bytes[i+3])<<24);
    };
    auto real=[&](std::size_t i){
        static_assert(sizeof(float)==4,"32-bit float required");
        auto u=word(i);float v;std::memcpy(&v,&u,4);return v;
    };
    if(word(4)!=171||word(692)!=size)return false;
    const int idx=frame*19+(motif<9?0:motif-8);
    std::size_t at=word(8+idx*4),end=word(12+idx*4);
    if(at<696||at>end||end>size||end-at<4)return false;
    U count=word(at);at+=4;
    if(count>4096)return false;
    Paths result;
    for(U n=0;n<count;n++){
        if(end-at<12)return false;
        float x=real(at),y=real(at+4);U lines=word(at+8);at+=12;
        if(!std::isfinite(x)||!std::isfinite(y)||lines>16)return false;
        bool keep=x*x+y*y<=radius*radius;
        for(U j=0;j<lines;j++){
            if(end-at<4)return false;
            U points=word(at);at+=4;
            if(points<2||points>128||points>(end-at)/8)return false;
            if(keep){
                auto& path=result.emplace_back();path.reserve(points);
                for(U k=0;k<points;k++){
                    float a=real(at+8*k),b=real(at+8*k+4);
                    if(!std::isfinite(a)||!std::isfinite(b))return false;
                    path.push_back({a,b});
                }
            }
            at+=points*8;
        }
    }
    if(at!=end||result.empty())return false;
    dst.swap(result);return true;
}
} // namespace MarsMix
