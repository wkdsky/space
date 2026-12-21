#include "space/Core/JTSBMBatteryState.h"

namespace
{
struct FBMProduct
{
    const TCHAR* Name;
    FName Flag;
    int32 Kg;
};
const FBMProduct Goods[] = {
    {TEXT("B1 生物数据"), TEXT("B1SurveyBio"), 2},
    {TEXT("B1 地形数据"), TEXT("B1SurveyPlan"), 4},
    {TEXT("B1 通风密钥卡"), TEXT("B1SurveyKey"), 6},
    {TEXT("B2 生物数据"), TEXT("Mars_B2_Biology"), 4},
    {TEXT("B2 地形数据"), TEXT("Mars_B2_Terrain"), 8},
    {TEXT("B2 辐射光控制"), TEXT("Mars_B2_UVC"), 12},
    {TEXT("B3 生物数据"), TEXT("Mars_B3_Biology"), 8},
    {TEXT("B3 地形数据"), TEXT("Mars_B3_Terrain"), 12},
    {TEXT("B3 冷凝器权限"), TEXT("Mars_B3_Condenser_Granted"), 18},
    {TEXT("蠕王信息密钥"), TEXT("Mars_Worm_Fingerprint"), 4}
};
static_assert(UE_ARRAY_COUNT(Goods) == FJTSBMBatteryState::ProductCount);
bool ValidProduct(int32 Index) { return Index >= 0 && Index < UE_ARRAY_COUNT(Goods); }
}

int32 FJTSBMBatteryState::Price(int32 Index) { return ValidProduct(Index) ? Goods[Index].Kg : 0; }
FName FJTSBMBatteryState::ModuleFlag(int32 Index) { return ValidProduct(Index) ? Goods[Index].Flag : NAME_None; }
FText FJTSBMBatteryState::Product(int32 Index)
{
    return ValidProduct(Index) ? FText::FromString(Goods[Index].Name) : FText::GetEmpty();
}

// Keep saved bit positions and RPC product IDs stable when a page is hidden.
bool FJTSBMBatteryState::IsListed(int32 Index, bool bHasPlan) const
{
    if (!ValidProduct(Index)) return false;
    if (Index == 9) return bWormKingDefeated;
    return bHasPlan || Index == 0 || Index == 3 || Index == 6;
}

int32 FJTSBMBatteryState::ShopPosition(int32 Index, bool bHasPlan) const
{
    int32 Count = 0;
    for (int32 I = 0; I <= Index && I < ProductCount; ++I)
        Count += IsListed(I, bHasPlan);
    return Count;
}

int32 FJTSBMBatteryState::ShopCount(bool bHasPlan) const
{
    return ShopPosition(ProductCount - 1, bHasPlan);
}

int32 FJTSBMBatteryState::NextProduct(int32 Index, int32 Direction, bool bHasPlan) const
{
    if (!ValidProduct(Index)) return 0;
    do
    {
        Index = (Index + ProductCount + (Direction < 0 ? -1 : 1)) % ProductCount;
    } while (!IsListed(Index, bHasPlan));
    return Index;
}

FText FJTSBMBatteryState::PurchaseError(int32 Index, bool bHasScent, bool bHasPlan) const
{
    if (!IsListed(Index, bHasPlan)) return FText::FromString(TEXT("未开放"));
    if (Owns(Index)) return FText::FromString(TEXT("✓ 已写入通讯器"));
    if ((Index == 5 || Index == 8) && !Owns(Index - 1))
        return FText::FromString(TEXT("锁定 · 需先购买 ") + Product(Index - 1).ToString());
    if (Index == 9 && !bHasScent) return FText::FromString(TEXT("锁定 · 需背包携带蠕王信息素"));
    if (ReserveSeconds < 15.f * Price(Index))
        return FText::FromString(FString::Printf(TEXT("还差 %.2f kg"), Price(Index) - PoolKg()));
    return FText::GetEmpty();
}

bool FJTSBMBatteryState::Purchase(int32 Index, bool bHasScent, bool bHasPlan)
{
    if (!PurchaseError(Index, bHasScent, bHasPlan).IsEmpty()) return false;
    ReserveSeconds -= 15.f * Price(Index);
    if (!HasFuel()) bPowered = false;
    PurchasedShopFlags |= 1 << Index;
    return true;
}
