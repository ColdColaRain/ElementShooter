
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Weapon/WeaponType.h"
#include "PurchaseBoardWidget.generated.h"


class UEconomyManagementComponent;
class ALumine;
class UTextBlock;
class UButton;

UCLASS()
class ELEMENTSHOOTER_API UPurchaseBoardWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	
	virtual void NativeOnInitialized() override;
	
	// 六个购买按钮的点击回调（UFUNCTION 供 AddDynamic 绑定）。
	UFUNCTION()
	void OnSMGButtonClicked();
	UFUNCTION()
	void OnRifleButtonClicked();
	UFUNCTION()
	void OnSniperButtonClicked();
	UFUNCTION()
	void OnShotgunButtonClicked();
	UFUNCTION()
	void OnPistolButtonClicked();
	UFUNCTION()
	void OnRevolverButtonClicked();

	// 按钮 Hover 回调：在 InfoText 显示对应武器的详细介绍（文字来自 WeaponIntroduction）。
	UFUNCTION()
	void OnSMGButtonHovered();
	UFUNCTION()
	void OnRifleButtonHovered();
	UFUNCTION()
	void OnSniperButtonHovered();
	UFUNCTION()
	void OnShotgunButtonHovered();
	UFUNCTION()
	void OnPistolButtonHovered();
	UFUNCTION()
	void OnRevolverButtonHovered();

	// Unhover：任一按钮鼠标离开，InfoText 回退到 NoHover 提示文字。
	UFUNCTION()
	void OnAnyButtonUnhovered();

	// 统一写入 InfoText 的显示文字。
	void SetInfoText(const FString& Text);

	// 统一购买入口：六个按钮都转到这里，后续接经济系统扣款/发枪只改这一处。
	void RequestPurchase(EWeaponType WeaponType);
	
	void CheckWeaponAvailability();
	
	UPROPERTY(meta = (BindWidget))
	UButton* PurchaseSMGButton;
	
	UPROPERTY(meta = (BindWidget))
	UButton* PurchaseRifleButton;
	
	UPROPERTY(meta = (BindWidget))
	UButton* PurchaseSniperButton;
	
	UPROPERTY(meta = (BindWidget))
	UButton* PurchaseShotgunButton;
	
	UPROPERTY(meta = (BindWidget))
	UButton* PurchasePistolButton;

	UPROPERTY(meta = (BindWidget))
	UButton* PurchaseRevolverButton;

	UPROPERTY(meta = (BindWidget))
	UTextBlock* ValueText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* InfoText;
	
private:
	
	UPROPERTY()
	ALumine* Character;
	
	UPROPERTY()
	UEconomyManagementComponent* EcoComp;
	
	
};
