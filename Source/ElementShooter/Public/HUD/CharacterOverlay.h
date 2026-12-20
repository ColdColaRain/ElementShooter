
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CharacterOverlay.generated.h"


class UMultiplayerSessionsSubsystem;
class UButton;
class UTextBlock;
class UProgressBar;
class UImage;
class UVerticalBox;

enum class EFadeState : int8
{
	EFS_InFade,
	EFS_NotFade
};

/** 元素爆发警告的生命周期：隐藏 → 淡入 → 停留 → 淡出 → 回到隐藏（等待下次触发） */
enum class EElementBurstWarningPhase : uint8
{
	EBWP_Hidden,
	EBWP_FadeIn,
	EBWP_Hold,
	EBWP_FadeOut
};

/** 比赛公告（胜负 / 下包）的生命周期：隐藏 → 淡入 → 停留 2s → 淡出 → 隐藏 */
enum class EMatchAnnouncementPhase : uint8
{
	EMAP_Hidden,
	EMAP_FadeIn,
	EMAP_Hold,
	EMAP_FadeOut
};

UCLASS()
class ELEMENTSHOOTER_API UCharacterOverlay : public UUserWidget
{
	GENERATED_BODY()
	
public:
	
	UPROPERTY(meta = (BindWidget))
	UProgressBar* HealthBar;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* HealthText;
	
	UPROPERTY(meta = (BindWidget))
	UImage* ElementImage;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* ScoreAmountText;
	
	UPROPERTY(meta = (BindWidget))
	UVerticalBox* KillFeedBox;
	
	UPROPERTY(meta = (BindWidget))
	UImage* GetHitWarningImageLeft;
	
	UPROPERTY(meta = (BindWidget))
	UImage* GetHitWarningImageRight;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* TotalAmmoAmountText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* AmmoAmountText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* WeaponInfoText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* MagText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* AmmoText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* CountdownText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* ElementalBurstWarningText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* ElementalBurstWarningText2;
	
	UPROPERTY(meta = (BindWidget))
	UImage* ElementalBurstWarningBG;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* PingText;
	
	UPROPERTY(meta = (BindWidget))
	UButton* ExitButton;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* RedTeamScoreText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* BlueTeamScoreText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* BombDealingText;
	
	UPROPERTY(meta = (BindWidget))
	UProgressBar* BombDealingBar;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* MatchAnnouncementText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* CurrentValueText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* SpectateInfoText;
	
	UPROPERTY(meta = (BindWidget))
	UButton* SettingsButton;

	float GetHitImageOpacity;
	float WarningTargetOpacity;
	void SetWarningImageOpacityAndColor(float TargetOpacity, FVector RGB);
	void SetWeaponHUDOpacity(float TargetOpacity);
	
	void SetElementalBurstWarning(const FString& ReactionName);

	/** 全局比赛公告：文字 + 淡入 → 停留 2s → 淡出。所有人可见（由 Controller Client RPC 驱动）。 */
	void SetMatchAnnouncement(const FString& Text);

	/** 观战提示条：非空显示并写入文字，空串隐藏。 */
	void SetSpectateInfo(const FString& Text);
	
	UFUNCTION()
	void ExitButtonClicked();

	/** Overlay 上的设置入口按钮：打开/关闭最顶端的设置二级菜单。 */
	UFUNCTION()
	void SettingsButtonClicked();
		
	UFUNCTION()
	void OnDestroySession(bool bWasSuccessful);
	
	UPROPERTY(EditAnywhere, Category = "Element Burst Warning")
	float ElementalBurstHoldDuration = 3.f;
	
	UPROPERTY(EditAnywhere, Category = "Element Burst Warning")
	float ElementalBurstFadeDuration = 0.25f;

	UPROPERTY(EditAnywhere, Category = "Match Announcement")
	float MatchAnnouncementHoldDuration = 2.f;

	UPROPERTY(EditAnywhere, Category = "Match Announcement")
	float MatchAnnouncementFadeDuration = 0.25f;
	
	// Element Textures
	UPROPERTY(EditAnywhere, Category = "Element Icon")
	UTexture2D* FireIcon;
	
	UPROPERTY(EditAnywhere, Category = "Element Icon")
	UTexture2D* ElectricIcon;
	
	UPROPERTY(EditAnywhere, Category = "Element Icon")
	UTexture2D* WaterIcon;
	
	UPROPERTY(EditAnywhere, Category = "Element Icon")
	UTexture2D* IceIcon;
	
protected:
	
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;
	
private:

	/** 同时对警告文本和 BGImg 设置 RenderOpacity，保证两者同步淡入淡出 */
	void SetElementalBurstOpacity(float NewOpacity);

	/** Hold 计时结束 → 切到淡出 */
	void StartElementalBurstFadeOut();

	/** 比赛公告动画：设置 RenderOpacity */
	void SetMatchAnnouncementOpacity(float NewOpacity);
	/** 比赛公告 Hold 计时结束 → 切到淡出 */
	void StartMatchAnnouncementFadeOut();
	
	EFadeState FadeState = EFadeState::EFS_NotFade;

	// 元素爆发警告动画状态（独立于受击警告，避免互相干扰）
	EElementBurstWarningPhase BurstWarningPhase = EElementBurstWarningPhase::EBWP_Hidden;
	float BurstWarningCurrentOpacity = 0.f;
	float BurstWarningTargetOpacity = 0.f;
	FTimerHandle BurstWarningHoldTimerHandle;

	// 比赛公告动画状态（独立于元素爆发警告）
	EMatchAnnouncementPhase MatchAnnouncementPhase = EMatchAnnouncementPhase::EMAP_Hidden;
	float MatchAnnouncementCurrentOpacity = 0.f;
	float MatchAnnouncementTargetOpacity = 0.f;
	FTimerHandle MatchAnnouncementHoldTimerHandle;
	
	UPROPERTY()
	UMultiplayerSessionsSubsystem* MultiplayerSessionsSubsystem;
	
	UPROPERTY()
	APlayerController* PlayerController;
};
