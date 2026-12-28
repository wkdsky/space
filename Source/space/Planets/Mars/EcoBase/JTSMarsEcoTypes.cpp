#include "JTSMarsEcoTypes.h"
#include "JTSMarsMixConsole.h"
#include "GameFramework/PlayerState.h"

void FJTSEcoSave::Migrate(TSet<FName>& Flags)
{
	const FName Power(TEXT("Mars_Power"));
	if (Schema == 0)
	{
		Schema = 1;
		Branches.SetNum(3);
		for (int32 I = 0; I < 3; ++I)
		{
			auto& B = Branches[I];
			B.BranchId = I;
			if (Flags.Contains(Power) || Flags.Contains(FName(*FString::Printf(TEXT("Mars_Sector_%c_Repaired"), 'A'+I))))
			{
				B.WireState = EJTSEcoWire::Repaired;
				B.BoxState = EJTSEcoBox::Ready;
				B.bClean = true;
			}
		}
	}
	if (Schema == 1)
	{
		Schema = 2;
		// R5 had one excavation per line. A completed line stays complete, without charging new stock.
		Branches.SetNum(3);
		for (auto& B : Branches)
		{
			B.RepairedMask = B.WireState == EJTSEcoWire::Repaired ? 0xff : 0;
			B.FoundMask = B.WireState == EJTSEcoWire::Exposed ? 1 : B.RepairedMask;
		}
	}
	bPowered |= Flags.Contains(Power);
	if (bPowered) Flags.Add(Power);
}

bool FJTSEcoBranch::DigOrPatch(int32 Gap, int32 Count, int32 Taken, int32& Spent)
{
	if (Count<1 || Count>8 || Gap<0 || Gap>=Count || WireState==EJTSEcoWire::Repaired) return false;
	const int32 Bit=1<<Gap;
	if (RepairedMask & Bit) return false;
	if (FoundMask & Bit)
	{
		if (Spent<0 || Spent>=int32(FPlatformMath::CountBits(uint32(Taken & 0xfff)))) return false;
		++Spent;
		RepairedMask |= Bit;
	}
	FoundMask |= Bit;
	WireState=RepairedMask==((1<<Count)-1) ? EJTSEcoWire::Repaired : EJTSEcoWire::Exposed;
	++Revision;
	return true;
}

bool FJTSEcoBranch::AdvanceBox(const FJTSItemInstance& Held, FGuid Expected, TSet<FGuid>& Used,
	TFunctionRef<bool()> Consume)
{
	if (BranchId < 0 || BranchId > 2) return false;
	if (BoxState == EJTSEcoBox::Closed)
	{
		if (Held.ItemId != EJTSItemId::EcoProbeSpade || Held.StackCount != 1 ||
			!Expected.IsValid() || Held.InstanceId != Expected) return false;
		Diagnosis = BranchId == 2 ? EJTSEcoFault::Tripped : EJTSEcoFault::Burnt;
		BoxState = EJTSEcoBox::Diagnosed;
	}
	else if (BoxState == EJTSEcoBox::Diagnosed)
	{
		BoxState = BranchId == 2 ? EJTSEcoBox::Ready : EJTSEcoBox::Empty;
	}
	else if (BoxState == EJTSEcoBox::Empty && BranchId != 2 && Diagnosis == EJTSEcoFault::Burnt)
	{
		if (Held.ItemId != EJTSItemId::CombinerCoreModule || Held.StackCount != 1 ||
			!FMath::IsFinite(Held.Durability) || (Held.Durability != -1 && Held.Durability <= 0) ||
			!Expected.IsValid() || Held.InstanceId != Expected || Used.Contains(Expected)) return false;
		Used.Add(Expected);
		if (!Consume()) { Used.Remove(Expected); return false; }
		BoxState = EJTSEcoBox::Ready;
	}
	else return false;
	++Revision;
	return true;
}

EJTSEcoCue FJTSEcoBranch::Pulse()
{
	if (RockMask != 0) return EJTSEcoCue::Arc;
	if (BoxState != EJTSEcoBox::Ready || bClean) return EJTSEcoCue::Cancel;
	bClean = true;
	++Revision;
	return EJTSEcoCue::Sweep;
}

bool FJTSMixValues::Valid() const
{
	for (int32 I=0; I<4; ++I)
		if (!FMath::IsFinite(Get(I)) || Get(I)<(I?0:90) || Get(I)>(I?270:180)) return false;
	return true;
}

bool FJTSMixSlot::Claim(APlayerState* PS, double Now)
{
	if (!PS || OwnerPlayerState) return false;
	OwnerPlayerState = PS;
	++Epoch;
	Seq = 0;
	LastContact = Now;
	LastPacket = Now - .05;
	return true;
}

void FJTSMixSlot::Release()
{
	OwnerPlayerState = nullptr;
	Station.Reset();
	StableSince = -1;
	++Epoch;
}

bool FJTSMixSlot::Adjust(int32 InEpoch, int32 InSeq, FJTSMixValues Next, bool Held, double Now)
{
	const double Dt = Now - LastPacket;
	if (!OwnerPlayerState || Epoch != InEpoch || InSeq <= Seq || Dt < .039 || !Next.Valid()) return false;
	bool Moved=false;
	for (int32 I=0; I<4; ++I)
	{
		const double Delta=FMath::Abs(Next.Get(I)-Readings.Get(I));
		if (Delta > (I?540.:180.)*FMath::Min(.5, Dt+.015)) return false;
		Moved |= Delta>0.;
	}
	// An accepted change releases the detent and moves in the same packet. A click alone preserves it.
	if (bLocked && Moved) Unlock();
	Readings = Next;
	LastPacket = Now;
	Seq = InSeq;
	StableSince = Held || bLocked ? -1 : Now;
	return true;
}

bool FJTSMixSlot::Settle(const MarsMix::Tube& Tube, double Now)
{
	if (!OwnerPlayerState || bLocked || StableSince < 0 || Now-StableSince < .45) return false;
	StableSince = -1;
	bLocked = MarsMix::Check(Tube,Values(Readings));
	return true;
}

void FJTSMixSlot::Unlock()
{
	bLocked = false;
	StableSince = -1;
}

void FJTSMixSlot::Reset(const MarsMix::Tube& Tube)
{
	Unlock();
	for (int32 I=0; I<4; ++I) Readings.At(I) = Tube.start[I];
}
