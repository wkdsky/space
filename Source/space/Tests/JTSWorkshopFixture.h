#pragma once
#include "space/Core/JTSMineProgress.h"

namespace WorkshopTest
{
    inline void UnlockLine(FJTSMineProgress& Mine)
    {
        for(int Id:{20,21,22,23,24,25,27,28,29,30,31,34,38,39,40,41,42,43,63,66})
            Mine.Skills.Levels[Id]=1;
        Mine.Skills.Levels[51]=2;
        Mine.Product.Y=500;
    }

    // No special build command. Exercise the real footprint, socket and belt validation.
    inline bool Build(FJTSMineProgress& Mine,int Model,bool WithWeapons=true,FIntPoint Offset=FIntPoint::ZeroValue)
    {
        using namespace JTSShop;
        auto& S=Mine.Workshop;
        UnlockLine(Mine);
        auto Place=[&](int Kind,int X,int Y)
        {
            FShopOrder O; O.Revision=S.Revision; O.A=Kind; O.Point=FIntPoint(X,Y)+Offset;
            return S.Edit(O,Mine.Skills,&Mine).IsEmpty()?S.Serial:0;
        };
        auto Link=[&](int From,int To,int In)
        {
            if(!From || !To)return false;
            FShopOrder O; O.Op=EShopOp::Connect; O.Revision=S.Revision; O.A=From; O.B=To; O.In=In;
            auto P=S.Find(From)->Port(true,0,true);
            auto End=S.Find(To)->Port(false,In,true);
            O.Path.Add(P);
            while(P.X<End.X-2){++P.X; O.Path.Add(P);}
            while(P.Y!=End.Y){P.Y+=P.Y<End.Y?1:-1; O.Path.Add(P);}
            while(P.X<End.X){++P.X; O.Path.Add(P);}
            return S.Edit(O,Mine.Skills,&Mine).IsEmpty();
        };
        int Last=Place(Light,12,6);
        for(int I=0;I<3;++I)if(!Link(Place(I,2,3+4*I),Last,I))return false;
        for(int I=1;I<=Model;++I)
        {
            int Next=Place(Light+I,12+I*10,5);
            if(!Link(Last,Next,0))return false;
            Last=Next;
        }
        if(!Link(Last,Place(Arming,22+Model*10,6),0))return false;
        if(WithWeapons)
        {
            int Feed=Place(Blank,2,17);
            if(!Link(Feed,Place(Model==2?Laser:Pistol,12,17),0))return false;
        }
        FShopOrder Run; Run.Revision=S.Revision; Run.Op=EShopOp::PowerAll; Run.A=1;
        return S.Edit(Run,Mine.Skills,&Mine).IsEmpty();
    }
}
