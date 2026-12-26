#include "space/Planets/Mars/JTSReclaimEcology.h"

namespace Reclaim
{
FRoller FRoller::For(const FJTSReclaimSkillState& Skills)
{
    const int Wide=Skills.Level(55), Giant=Skills.Level(58);
    const bool Twin=Skills.Unlocked(56);
    const double Extra=FMath::Max(0,Wide-(Giant || Twin ? 0 : 1));
    const double Scale=1.+.15*Extra/(2.+Extra)+.08*FMath::Max(0,Giant-1)/(2.+Giant)
        + (Giant && Twin ? .05 : 0.);
    // Drum spans and centers match the four authored heads, including the second row.
    const double Width=(Giant ? 260. : Twin ? 233. : Wide ? 220. : 125.)*Scale;
    const double Density=(1.+.45*Wide/(2.+Wide))*(Twin ? 1.5 : 1.)*(1.+.85*Giant/(1.+Giant));
    const double Offset=Giant && Twin ? 166. : Skills.Unlocked(54) ? 113. : Skills.Unlocked(53) ? 102. : 0.;
    return {Scale,Width,FMath::Max(15.,190./((1.+Skills.Level(4))*Density)),Offset+46.};
}

double WindSpeed(const FJTSReclaimSkillState& Skills)
{
    const int Tier=Skills.Level(7);
    if(!Tier) return 0.;
    const double Surge=Skills.Level(8);
    const double Chain=Tier==Rows && Skills.Unlocked(9) ? 2.8 : .9+.1*Tier;
    return 320.*Chain*(1.+Surge/(5.+Surge));
}

int Row(double Y,double Half)
{
    return Half>0 ? FMath::Clamp(int((Y+Half)*Rows/(2*Half)),0,Rows-1) : INDEX_NONE;
}

int CellAt(const FVector& P,const FVector& E)
{
    if(FMath::Abs(P.X)>=E.X || FMath::Abs(P.Y)>=E.Y) return INDEX_NONE;
    return Row(P.Y,E.Y)*Cols+FMath::Clamp(int((E.X-P.X)*Cols/(2*E.X)),0,Cols-1);
}

int FertilizerYield(const FJTSMineProgress& S,int Base)
{
    return int32(FMath::Min<int64>(MAX_int32,int64(Base)+S.Skills.Level(10)));
}

void PrepareSoil(FJTSMineProgress& S)
{
    S.SoilActivity.SetNumZeroed(Cells);
    if(S.SoilStock.IsEmpty()) S.SoilStock.Init(1.f,Cells);
    else S.SoilStock.SetNumZeroed(Cells);
    S.FertilizerSeconds.SetNumZeroed(Cells);
    S.CompostSeconds.SetNumZeroed(Cells);
}

static float Potency(const FJTSMineProgress& S)
{
    const float Rank=S.Skills.Level(11);
    return Rank/(4.f+Rank);
}

float Fertility(const FJTSMineProgress& S,int Cell)
{
    if(!S.Skills.Unlocked(49) || !S.Skills.Unlocked(47)) return 1.f;
    const float Bonus=.5f+Potency(S);
    const float High=S.Skills.Level(19);
    return 1.f+(S.FertilizerSeconds[Cell]>0 ? Bonus : 0.f)
        +(S.CompostSeconds[Cell]>0 && S.Skills.Unlocked(18) ? Bonus+High/(3.f+High) : 0.f);
}

void ApplyDose(FJTSMineProgress& S,int Cell,bool Automatic)
{
    if(!S.Skills.Unlocked(49) || !S.Skills.Unlocked(47)) return;
    const float Power=Potency(S);
    S.SoilActivity[Cell]=FMath::Min(100.f,S.SoilActivity[Cell]+40.f*(1.f+Power));
    S.SoilStock[Cell]=FMath::Min(6.f,S.SoilStock[Cell]+1.f);
    (Automatic ? S.CompostSeconds : S.FertilizerSeconds)[Cell]=15.f+10.f*Power;
}

// Prefer lanes without this source's buff, then the least active cell.
// The independent east and west sources can overlap even on a single lane.
static bool Spray(FJTSMineProgress& S,int Lanes,bool Automatic,int& Used)
{
    const auto& Seconds=Automatic ? S.CompostSeconds : S.FertilizerSeconds;
    int Target=INDEX_NONE;
    float Best=MAX_flt;
    for(int I=0; I<Lanes*Cols; ++I)
    {
        if(Used & (1<<(I/Cols))) continue;
        const float Score=S.SoilActivity[I]+Seconds[I]*8.f;
        if(Score<Best) { Best=Score; Target=I/Cols; }
    }
    if(Target==INDEX_NONE) return false;
    Used|=1<<Target;
    for(int I=0; I<Cols; ++I) ApplyDose(S,Target*Cols+I,Automatic);
    return true;
}

static void AdvanceSwarm(FJTSMineProgress& S,float Dt)
{
    const int Cap=S.SwarmCapacity();
    S.SwarmRatioIndex=FMath::Clamp(S.SwarmRatioIndex,0,2);
    // Reconcile a legacy save or an external delivery/debug removal once.
    const int Total=FMath::Clamp(S.Worms,0,Cap);
    S.LarvaeCount=FMath::Clamp(S.LarvaeCount,0,Total);
    S.AdultCount=Total-S.LarvaeCount;
    S.Worms=Total;
    if(!S.Skills.Unlocked(50)) return;

    auto& T=S.ReclaimTimers;
    const int Pods=S.Skills.Unlocked(15) ? 1+S.Skills.Level(52) : 0;
    const float Rate=1.f+.25f*S.Skills.Level(14);
    const float BirthPeriod=FMath::Max(1.5f,8.f/Rate);
    const float MaturationPeriod=FMath::Max(1.f,10.f/(Rate*(1+Pods)));
    const float Lifetime=120.f*(1.f+.25f*S.Skills.Level(17));
    T.Aging+=Dt*S.AdultCount;
    const int Lost=FMath::Clamp(FMath::FloorToInt(T.Aging/Lifetime),0,S.AdultCount);
    T.Aging-=Lost*Lifetime;
    S.AdultCount-=Lost;
    if(!S.AdultCount) T.Aging=0;
    T.Birth+=Dt;
    if(T.Birth>=BirthPeriod)
    {
        T.Birth=FMath::Fmod(T.Birth,BirthPeriod);
        S.LarvaeCount+=FMath::Min(1+Pods,Cap-S.AdultCount-S.LarvaeCount);
    }
    if(S.LarvaeCount>0 && S.AdultCount<S.AdultTarget())
    {
        T.Maturation+=Dt;
        if(T.Maturation>=MaturationPeriod)
        {
            T.Maturation=FMath::Fmod(T.Maturation,MaturationPeriod);
            --S.LarvaeCount;
            ++S.AdultCount;
        }
    }
    else T.Maturation=0;
    S.Worms=S.AdultCount+S.LarvaeCount;
}

void AdvanceSoil(FJTSMineProgress& S,float Dt)
{
    PrepareSoil(S);
    const bool Active=S.Skills.Unlocked(49);
    if(Active) AdvanceSwarm(S,Dt);
    const float Gain=Active ? 1.f+2.f*FMath::Sqrt(float(S.Worms)) : 0.f;
    for(int I=0; I<Cells; ++I)
    {
        float& A=S.SoilActivity[I];
        float& Stock=S.SoilStock[I];
        S.FertilizerSeconds[I]=FMath::Max(0.f,S.FertilizerSeconds[I]-Dt);
        S.CompostSeconds[I]=FMath::Max(0.f,S.CompostSeconds[I]-Dt);
        A=Active ? FMath::Clamp(A+Dt*(Gain-(Stock<1.f?.6f:0.f)),0.f,100.f) : 0.f;
        // A bare bed still supports manual work, without worms or a fertilizer bonus.
        Stock=FMath::Clamp(Stock+Dt*(.125f+A/400.f),0.f,6.f);
    }
    if(!Active) return;
    auto& T=S.ReclaimTimers;
    const int Lanes=S.Skills.Level(7);
    if(Lanes && S.Skills.Unlocked(12) && S.Skills.Unlocked(47))
    {
        int East=0;
        T.Doser=FMath::Min(5.f,T.Doser+Dt);
        if(S.FeederStock>0 && T.Doser>=5.f && Spray(S,Lanes,false,East))
        {
            --S.FeederStock;
            T.Doser=0;
        }
        if(S.Skills.Unlocked(18) && S.Skills.Unlocked(15))
        {
            T.Compost=FMath::Min(CompostPeriod,T.Compost+Dt);
            // Keep one larva in reserve when the adults still need replacements.
            if(T.Compost>=CompostPeriod && S.LarvaeCount>(S.AdultCount<S.AdultTarget() ? 1 : 0))
            {
                const int Coverage=FMath::Min(Lanes,1+FMath::Min(Rows-1,S.Skills.Level(19)));
                int West=0;
                for(int I=0; I<Coverage; ++I) Spray(S,Lanes,true,West);
                --S.LarvaeCount;
                --S.Worms;
                T.Compost=0;
            }
        }
    }
    if(!S.Skills.Unlocked(16) || !S.AdultCount) return;
    float Work=0.f;
    for(int I=0; I<Cells; ++I)
        Work+=S.SoilActivity[I]*.01f*Fertility(S,I);
    T.Tilling=FMath::Min(2.f,T.Tilling+Dt*S.AdultCount*Work/(30.f*Cells));
}

int ChooseTillingCell(const FJTSMineProgress& S,int Lanes)
{
    // When a chain is available, keep unattended production on collectible rows.
    const int Count=Cols*(Lanes ? Lanes : Rows);
    for(int I=0; I<Count; ++I)
    {
        const int Cell=(FMath::Clamp(S.NextTillingCell,0,Cells-1)+I)%Count;
        if(S.SoilActivity[Cell]>0.f && S.SoilStock[Cell]>=1.f) return Cell;
    }
    return INDEX_NONE;
}
}
