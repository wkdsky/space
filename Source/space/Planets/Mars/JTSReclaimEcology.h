#pragma once

#include "space/Core/JTSMineProgress.h"

// One row per rear blower, three cells from the collector back to the wall.
namespace Reclaim
{
    constexpr int Rows=5, Cols=3, Cells=Rows*Cols;
    constexpr int Capacity=30;
    constexpr float CompostPeriod=8.f;

    struct FRoller
    {
        double MeshScale;
        double Width;
        double Spacing;
        double HeadOffset;
        // Charge soil per traveled distance so a finer pitch really yields more on the same pass.
        double StockCost() const { return FMath::Max(.15,Spacing/190.); }
        static FRoller For(const FJTSReclaimSkillState& Skills);
    };

    double WindSpeed(const FJTSReclaimSkillState& Skills);
    int Row(double Y,double Half);
    int CellAt(const FVector& P,const FVector& Extent);
    int FertilizerYield(const FJTSMineProgress& S,int Base);
    float Fertility(const FJTSMineProgress& S,int Cell);
    void PrepareSoil(FJTSMineProgress& S);
    void ApplyDose(FJTSMineProgress& S,int Cell,bool Automatic=false);
    void AdvanceSoil(FJTSMineProgress& S,float Dt);
    int ChooseTillingCell(const FJTSMineProgress& S,int Lanes);
}
