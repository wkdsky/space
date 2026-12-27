#include "JTSMarsMixProjectorComponent.h"
#include "JTSMarsMixConsole.h"
#include "Async/Async.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "RHICommandList.h"
#include "RenderingThread.h"
#include "TimerManager.h"
#include "UnrealClient.h"

namespace
{
constexpr int32 Side=512;
constexpr float PixelsPerUnit=256.f/106.5f;

// Distance coverage with a max union. Shared strokes and coincident edges never add light.
void Stroke(TArray<FColor>& Pixels, FVector2f A, FVector2f B, int32 Channel)
{
	const float Left=FMath::Min(A.X,B.X), Right=FMath::Max(A.X,B.X);
	const float Top=FMath::Min(A.Y,B.Y), Bottom=FMath::Max(A.Y,B.Y);
	if (Left>514 || Top>514 || Right< -2 || Bottom< -2) return;
	const int32 X0=FMath::FloorToInt(FMath::Max(0.f,Left-2));
	const int32 X1=FMath::CeilToInt(FMath::Min(511.f,Right+2));
	const int32 Y0=FMath::FloorToInt(FMath::Max(0.f,Top-2));
	const int32 Y1=FMath::CeilToInt(FMath::Min(511.f,Bottom+2));
	const FVector2f D=B-A;
	const float Inv=1.f/FMath::Max(D.SizeSquared(),.0001f);
	for (int32 Y=Y0; Y<=Y1; ++Y)
	for (int32 X=X0; X<=X1; ++X)
	{
		FVector2f P(X+.5f,Y+.5f);
		if ((P-FVector2f(256,256)).SizeSquared()>65536) continue;
		const float T=FMath::Clamp(FVector2f::DotProduct(P-A,D)*Inv,0.f,1.f);
		const float Distance=(P-A-T*D).Size();
		if (Distance>=2) continue;
		auto& C=Pixels[Y*Side+X];
		uint8& V=Channel==0?C.R:Channel==1?C.G:Channel==2?C.B:C.A;
		V=FMath::Max(V,uint8(FMath::Min(1.f,2-Distance)*255));
	}
}
}

struct FJTSMixArt
{
	MarsMix::Puzzle Layout;
	MarsMix::Paths Plates[3][3];
	FString Names[3], Hints[3];
	TArray<FColor> Target[3];

	bool Load(const FString& Dir)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes,*(Dir/TEXT("Masks.m2"))) ||
			!UJTSMarsMixProjectorComponent::ValidPacket(Bytes)) return false;
		for (int32 I=0; I<3; ++I)
		for (int32 J=0; J<3; ++J)
		{
			const auto& T=Layout[I];
			if (!MarsMix::LoadMask(Bytes.GetData(),Bytes.Num(),T.ids[0],T.order[J],Plates[I][J])) return false;
			for (const auto& Path:Plates[I][J])
				for (const auto& P:Path)
					if (FMath::Abs(P.x)>2000 || FMath::Abs(P.y)>2000) return false;
		}
		Bytes.Empty();
		FString Json;
		TArray<TSharedPtr<FJsonValue>> Motifs;
		if (!FFileHelper::LoadFileToString(Json,*(Dir/TEXT("Motifs.json"))) ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Motifs) || Motifs.Num()!=27) return false;
		FString Labels[27], Advice[27];
		for (int32 J=0; J<27; ++J)
		{
			const TSharedPtr<FJsonObject>* Obj=nullptr;
			int32 Id;
			if (!Motifs[J]->TryGetObject(Obj) || !(*Obj)->TryGetNumberField(TEXT("id"),Id) || Id!=J ||
				!(*Obj)->TryGetStringField(TEXT("short"),Labels[J]) || !(*Obj)->TryGetStringField(TEXT("hint"),Advice[J])) return false;
		}
		for (int32 I=0; I<3; ++I)
		{
			auto& T=Layout[I];
			Names[I]=Labels[T.ids[0]]+Labels[T.ids[2]];
			Hints[I]=Advice[T.ids[0]];
			Target[I].SetNumZeroed(Side*Side);
			Draw(I,T.goal,true,Target[I]);
		}
		return true;
	}

	void Draw(int32 I, const MarsMix::Values& V, bool Goal, TArray<FColor>& Pixels) const
	{
		for (int32 J=0; J<3; ++J)
		{
			const auto M=MarsMix::Project(Layout[I],J+1,V);
			float S,C;
			FMath::SinCos(&S,&C,FMath::DegreesToRadians(float(M.deg)));
			S*=float(M.scale)*PixelsPerUnit;
			C*=float(M.scale)*PixelsPerUnit;
			for (const auto& Path:Plates[I][J])
			{
				FVector2f LastPoint=FVector2f::ZeroVector;
				bool First=true;
				for (const auto& P:Path)
				{
					const FVector2f Point(256+C*P.x-S*P.y,256+S*P.x+C*P.y);
					if (!First) Stroke(Pixels,LastPoint,Point,Goal?3:J);
					First=false;
					LastPoint=Point;
				}
			}
		}
	}
};

bool UJTSMarsMixProjectorComponent::ValidPacket(const TArray<uint8>& Bytes)
{
	if (Bytes.Num()!=25799040 || FMemory::Memcmp(Bytes.GetData(),"ARM2",4)) return false;
	auto Word=[&Bytes](int32 I)
	{
		return uint32(Bytes[I]) | uint32(Bytes[I+1])<<8 | uint32(Bytes[I+2])<<16 | uint32(Bytes[I+3])<<24;
	};
	if (Word(4)!=171 || Word(8)!=696 || Word(692)!=uint32(Bytes.Num())) return false;
	for (int32 I=8; I<692; I+=4)
		if (Word(I+4)<=Word(I) || Word(I+4)>uint32(Bytes.Num()) || (Word(I+4)&3)) return false;
	return true;
}

double UJTSMarsMixProjectorComponent::ShellMm(double Logical)
{
	return Logical<=850 ? Logical*1500/850 : 1500+(Logical-850)*600/204;
}

void UJTSMarsMixProjectorComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	++Generation;
	GetWorld()->GetTimerManager().ClearTimer(Timer);
	Art.Reset();
	Super::EndPlay(Reason);
}

void UJTSMarsMixProjectorComponent::Sync()
{
	auto* Hub=CastChecked<AJTSMarsMixConsole>(GetOwner());
	if (!FApp::CanEverRender() || Hub->GetNetMode()==NM_DedicatedServer || Hub->Slots.Num()!=3) return;
	if (Seed!=Hub->Seed || Round!=Hub->Round)
	{
		Seed=Hub->Seed;
		Round=Hub->Round;
		Dirty=Known=Busy=0;
		Art.Reset();
		const int32 Token=++Generation;
		auto NewArt=MakeShared<FJTSMixArt,ESPMode::ThreadSafe>();
		NewArt->Layout=Hub->Puzzle();
		const FString Dir=FPaths::ProjectContentDir()/DataDirectory;
		Async(EAsyncExecution::ThreadPool,[Weak=TWeakObjectPtr(this),Token,NewArt,Dir]()
		{
			if (!NewArt->Load(Dir))
			{
				UE_LOG(LogTemp,Error,TEXT("MarsMix: invalid ARM2 packet or Motifs.json in %s"),*Dir);
				return;
			}
			AsyncTask(ENamedThreads::GameThread,[Weak,Token,NewArt]()
			{
				auto* Self=Weak.Get();
				if (!Self || Self->Generation!=Token) return;
				Self->Art=NewArt;
				while (Self->Screens.Num()<3)
				{
					auto* RT=NewObject<UTextureRenderTarget2D>(Self);
					RT->bAutoGenerateMips=false;
					RT->ClearColor=FLinearColor::Transparent;
					RT->InitCustomFormat(Side,Side,PF_B8G8R8A8,true);
					RT->UpdateResourceImmediate(true);
					Self->Screens.Add(RT);
				}
				Self->OnReady.Broadcast();
				Self->Sync();
			});
		});
	}
	if (Art)
		for (int32 I=0; I<3; ++I)
			if (I!=Active || !(Known & (1<<I))) Queue(I,Hub->Slots[I].Readings);
}

FString UJTSMarsMixProjectorComponent::NameFor(int32 Index, bool Hint) const
{
	return Art && Index>=0 && Index<3 ? (Hint?Art->Hints[Index]:Art->Names[Index]):FString();
}

void UJTSMarsMixProjectorComponent::SetActiveTube(int32 Index)
{
	Active=Index;
	Sync();
}

void UJTSMarsMixProjectorComponent::Preview(int32 Index,FJTSMixValues Values)
{
	if (Art && Active==Index && Index>=0 && Index<3) Queue(Index,Values);
}

void UJTSMarsMixProjectorComponent::Queue(int32 Index,FJTSMixValues Values)
{
	const int32 Bit=1<<Index;
	if ((Known & Bit) && FJTSMixSlot::Values(Last[Index])==FJTSMixSlot::Values(Values)) return;
	Known|=Bit;
	Last[Index]=Values;
	Dirty|=Bit;
	Flush();
}

void UJTSMarsMixProjectorComponent::Flush()
{
	if (!Art || !Dirty) return;
	const double Now=GetWorld()->GetTimeSeconds();
	double Delay=1;
	for (int32 I=0; I<3; ++I)
	{
		const int32 Bit=1<<I;
		if (!(Dirty&Bit) || (Busy&Bit)) continue;
		if (Now<Next[I]) { Delay=FMath::Min(Delay,Next[I]-Now); continue; }
		Next[I]=Now+1./(Active==I?30.:18.);
		Dirty&=~Bit;
		Busy|=Bit;
		Async(EAsyncExecution::ThreadPool,[Weak=TWeakObjectPtr(this),Cache=Art,I,Token=Generation,V=Last[I]]()
		{
			TArray<FColor> Pixels=Cache->Target[I];
			Cache->Draw(I,FJTSMixSlot::Values(V),false,Pixels);
			AsyncTask(ENamedThreads::GameThread,[Weak,I,Token,Pixels=MoveTemp(Pixels)]() mutable
			{
				auto* Self=Weak.Get();
				if (!Self || Token!=Self->Generation) return;
				auto* Resource=Self->Screens[I]->GameThread_GetRenderTargetResource();
				ENQUEUE_RENDER_COMMAND(UploadMarsMix)([Resource,Pixels=MoveTemp(Pixels)](FRHICommandListImmediate& Cmd)
				{
					if (auto* Texture=Resource->GetRenderTargetTexture().GetReference())
						Cmd.UpdateTexture2D(Texture,0,FUpdateTextureRegion2D(0,0,0,0,Side,Side),Side*sizeof(FColor),
							reinterpret_cast<const uint8*>(Pixels.GetData()));
				});
				Self->Busy&=~(1<<I);
				Self->Flush();
			});
		});
	}
	if (Delay<1) GetWorld()->GetTimerManager().SetTimer(Timer,this,&ThisClass::Flush,float(Delay),false);
}
