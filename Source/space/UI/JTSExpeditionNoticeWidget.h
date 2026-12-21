#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "JTSExpeditionNoticeWidget.generated.h"
class UTextBlock;
UCLASS()
class SPACE_API UJTSExpeditionNoticeWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetBMShopUnlocks() { bBMShopUnlocks = true; }
	void SetMessage(const FText& Message, float InVerticalAnchor)
	{
		PendingMessage = Message;
		VerticalAnchor = FMath::Clamp(InVerticalAnchor, 0.f, 1.f);
	}
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& Geometry, float Dt) override;
private:
	FText PendingMessage;
	float VerticalAnchor = 1.f / 3.f;
	float Age = 0;
	bool bBMShopUnlocks = false;
	UPROPERTY(Transient) TObjectPtr<class UVerticalBox> ShopRows;
	void BuildShopRows(class UCanvasPanel* Root);
};
