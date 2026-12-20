
#include "HUD/CharacterOverlay.h"

#include "Character/Lumine.h"
#include "PlayerController/LuminePlayerController.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "TimerManager.h"
#include "Components/Button.h"
#include "GameFramework/GameModeBase.h"

void UCharacterOverlay::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	PlayerController = IsValid(PlayerController)? Cast<APlayerController>(GetWorld()->GetFirstPlayerController()) : PlayerController;
	
	if (IsValid(ElementImage))
	{
		ElementImage->SetOpacity(0.f);
	}

	SetWeaponHUDOpacity(0.f);

	if (IsValid(GetHitWarningImageLeft) && IsValid(GetHitWarningImageRight))
	{
		GetHitWarningImageLeft->SetRenderOpacity(0.f);
		GetHitWarningImageRight->SetRenderOpacity(0.f);
	}


	SetElementalBurstOpacity(0.f);
	BurstWarningPhase = EElementBurstWarningPhase::EBWP_Hidden;

	SetMatchAnnouncementOpacity(0.f);
	MatchAnnouncementPhase = EMatchAnnouncementPhase::EMAP_Hidden;
	
	if (IsValid(BombDealingText))
	{
		BombDealingText->SetVisibility(ESlateVisibility::Hidden);
	}
	if (IsValid(BombDealingBar))
	{
		BombDealingBar->SetVisibility(ESlateVisibility::Hidden);
	}
	// 观战提示条初始隐藏，只有死亡观战时由 Controller 显示。
	if (IsValid(SpectateInfoText))
	{
		SpectateInfoText->SetVisibility(ESlateVisibility::Hidden);
	}
	
	// 绑定按钮委托。
	if (IsValid(ExitButton) && !ExitButton->OnClicked.IsBound())
	{
		ExitButton->OnClicked.AddDynamic(this, &UCharacterOverlay::ExitButtonClicked);
	}
	// 设置入口按钮（Overlay 常驻）：转给本地 PC 开关最顶端的设置二级菜单。
	if (IsValid(SettingsButton) && !SettingsButton->OnClicked.IsBound())
	{
		SettingsButton->OnClicked.AddDynamic(this, &UCharacterOverlay::SettingsButtonClicked);
	}
	UGameInstance* GameInstance = GetGameInstance();
	if (IsValid(GameInstance))
	{
		MultiplayerSessionsSubsystem = GameInstance->GetSubsystem<UMultiplayerSessionsSubsystem>();
		if (IsValid(MultiplayerSessionsSubsystem))
		{
			MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.AddDynamic(this, &UCharacterOverlay::OnDestroySession);
		}
	}
	
}

void UCharacterOverlay::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (IsValid(GetHitWarningImageLeft) && IsValid(GetHitWarningImageRight) && FadeState == EFadeState::EFS_InFade)
	{
		// Start Fading.
		const float NewOpacity = FMath::FInterpTo(GetHitWarningImageLeft->GetRenderOpacity(), WarningTargetOpacity, InDeltaTime, 8.f);
        GetHitWarningImageLeft->SetRenderOpacity(NewOpacity);
        GetHitWarningImageRight->SetRenderOpacity(NewOpacity);

		if (FMath::IsNearlyEqual(NewOpacity, WarningTargetOpacity))
		{
			FadeState = EFadeState::EFS_NotFade;
		}
	}
	
	if (BurstWarningPhase == EElementBurstWarningPhase::EBWP_FadeIn ||
		BurstWarningPhase == EElementBurstWarningPhase::EBWP_FadeOut)
	{
		// 恒定速度插值，整个渐变恰好耗时 ElementalBurstFadeDuration 秒。
		const float FadeSpeed = 1.f / FMath::Max(ElementalBurstFadeDuration, KINDA_SMALL_NUMBER);
		const float NewBurstOpacity = FMath::FInterpConstantTo(
			BurstWarningCurrentOpacity, BurstWarningTargetOpacity, InDeltaTime, FadeSpeed);
		SetElementalBurstOpacity(NewBurstOpacity);

		if (BurstWarningPhase == EElementBurstWarningPhase::EBWP_FadeIn &&
			NewBurstOpacity >= BurstWarningTargetOpacity)
		{
			// 淡入完成 → 停留，起一次性定时器，到点后开始淡出。
			BurstWarningPhase = EElementBurstWarningPhase::EBWP_Hold;
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().SetTimer(
					BurstWarningHoldTimerHandle,
					this,
					&UCharacterOverlay::StartElementalBurstFadeOut,
					ElementalBurstHoldDuration,
					false);
			}
		}
		else if (BurstWarningPhase == EElementBurstWarningPhase::EBWP_FadeOut &&
			NewBurstOpacity <= BurstWarningTargetOpacity)
		{
			// 淡出完成 → 回到隐藏。它是 Overlay 的一部分，不 RemoveFromParent。
			BurstWarningPhase = EElementBurstWarningPhase::EBWP_Hidden;
		}
	}

	// 比赛公告：淡入 → 停留（Hold 由定时器切淡出）→ 淡出。独立于元素爆发警告。
	if (MatchAnnouncementPhase == EMatchAnnouncementPhase::EMAP_FadeIn ||
		MatchAnnouncementPhase == EMatchAnnouncementPhase::EMAP_FadeOut)
	{
		const float FadeSpeed = 1.f / FMath::Max(MatchAnnouncementFadeDuration, KINDA_SMALL_NUMBER);
		const float NewOpacity = FMath::FInterpConstantTo(
			MatchAnnouncementCurrentOpacity, MatchAnnouncementTargetOpacity, InDeltaTime, FadeSpeed);
		SetMatchAnnouncementOpacity(NewOpacity);

		if (MatchAnnouncementPhase == EMatchAnnouncementPhase::EMAP_FadeIn &&
			NewOpacity >= MatchAnnouncementTargetOpacity)
		{
			MatchAnnouncementPhase = EMatchAnnouncementPhase::EMAP_Hold;
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().SetTimer(
					MatchAnnouncementHoldTimerHandle,
					this,
					&UCharacterOverlay::StartMatchAnnouncementFadeOut,
					MatchAnnouncementHoldDuration,
					false);
			}
		}
		else if (MatchAnnouncementPhase == EMatchAnnouncementPhase::EMAP_FadeOut &&
			NewOpacity <= MatchAnnouncementTargetOpacity)
		{
			MatchAnnouncementPhase = EMatchAnnouncementPhase::EMAP_Hidden;
		}
	}
}

void UCharacterOverlay::NativeDestruct()
{
	Super::NativeDestruct();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MatchAnnouncementHoldTimerHandle);
	}
	
	if (IsValid(ExitButton) && ExitButton->OnClicked.IsBound())
	{
		ExitButton->OnClicked.RemoveDynamic(this, &UCharacterOverlay::ExitButtonClicked);
	}
	if (IsValid(MultiplayerSessionsSubsystem))
	{
		MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.RemoveDynamic(this, &UCharacterOverlay::OnDestroySession);
	}
}

void UCharacterOverlay::OnDestroySession(bool bWasSuccessful)
{
	if (!bWasSuccessful)
	{
		ExitButton->SetIsEnabled(true);
		return;
	}
	
	UWorld* World = GetWorld();
	if (!IsValid(World)) return;;
	
	AGameModeBase* GameMode = World->GetAuthGameMode<AGameModeBase>();
	if (GameMode)
	{
		// Built-in function.
        GameMode->ReturnToMainMenuHost();
	}
	else
	{
		PlayerController = IsValid(PlayerController)? Cast<APlayerController>(GetWorld()->GetFirstPlayerController()) : PlayerController;
		if (IsValid(PlayerController))
		{
			PlayerController->ClientReturnToMainMenuWithTextReason(FText());
		}
	}

 
}


void UCharacterOverlay::SetWarningImageOpacityAndColor(float TargetOpacity, FVector RGB)
{
	if (!IsValid(GetHitWarningImageLeft) || !IsValid(GetHitWarningImageRight)) return;
	
	GetHitWarningImageLeft->SetRenderOpacity(TargetOpacity);
	GetHitWarningImageRight->SetRenderOpacity(TargetOpacity);
	GetHitWarningImageLeft->SetBrushTintColor(FSlateColor(FLinearColor(RGB.X, RGB.Y, RGB.Z, 1.f)));
	GetHitWarningImageRight->SetBrushTintColor(FSlateColor(FLinearColor(RGB.X, RGB.Y, RGB.Z, 1.f)));

	FadeState = EFadeState::EFS_InFade;
	WarningTargetOpacity = 0.f;
}

void UCharacterOverlay::SetWeaponHUDOpacity(float TargetOpacity)
{
	TotalAmmoAmountText->SetRenderOpacity(TargetOpacity);
	MagText->SetRenderOpacity(TargetOpacity);
	AmmoAmountText->SetRenderOpacity(TargetOpacity);
	AmmoText->SetRenderOpacity(TargetOpacity);
	WeaponInfoText->SetRenderOpacity(TargetOpacity);
}

void UCharacterOverlay::SetElementalBurstWarning(const FString& ReactionName)
{
	// 完整句子在 C++ 拼好，蓝图只需摆文本 + 背景两个控件。
	if (IsValid(ElementalBurstWarningText))
	{
		ElementalBurstWarningText->SetText(FText::FromString(FString::Printf(
			TEXT("你被触发了%s元素爆发。"),
			*ReactionName)));
	}
	if (IsValid(ElementalBurstWarningText2))
	{
		ElementalBurstWarningText2->SetText(FText::FromString(TEXT("元素爆发伤害极大，请谨慎应对！")));
	}

	// 连续触发时先清掉上一次残留的 Hold 定时器，
	// 否则旧的淡出会在新动画途中把透明度拉到 0。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BurstWarningHoldTimerHandle);
	}

	// 从全透明重新播一遍：淡入 → 停留 → 淡出。
	BurstWarningCurrentOpacity = 0.f;
	BurstWarningTargetOpacity = 1.f;
	BurstWarningPhase = EElementBurstWarningPhase::EBWP_FadeIn;
	SetElementalBurstOpacity(0.f);
}

void UCharacterOverlay::ExitButtonClicked()
{
	// Avoid Spamming.
	ExitButton->SetIsEnabled(false);

	APlayerController* PC = IsValid(PlayerController) ? PlayerController : GetWorld()->GetFirstPlayerController();
	if (!IsValid(PC)) return;

	if (PC->HasAuthority())
	{
		if (IsValid(MultiplayerSessionsSubsystem))
		{
			MultiplayerSessionsSubsystem->DestroySession();
		}
		return;
	}
	
	ALumine* Character = Cast<ALumine>(PC->GetPawn());
	if (IsValid(Character))
	{
		Character->LeaveMatch();
	}
}

void UCharacterOverlay::SettingsButtonClicked()
{
	APlayerController* PC = IsValid(PlayerController) ? PlayerController : GetWorld()->GetFirstPlayerController();
	if (!IsValid(PC)) return;

	ALuminePlayerController* LuminePC = Cast<ALuminePlayerController>(PC);
	if (IsValid(LuminePC))
	{
		LuminePC->ToggleSettingsMenu();
	}
}

void UCharacterOverlay::StartElementalBurstFadeOut()
{
	BurstWarningTargetOpacity = 0.f;
	BurstWarningPhase = EElementBurstWarningPhase::EBWP_FadeOut;
}

void UCharacterOverlay::SetElementalBurstOpacity(float NewOpacity)
{
	// 用成员记录当前值，插值起点不依赖控件是否有效。
	BurstWarningCurrentOpacity = NewOpacity;

	if (IsValid(ElementalBurstWarningText))
	{
		ElementalBurstWarningText->SetRenderOpacity(NewOpacity);
	}
	if (IsValid(ElementalBurstWarningText2))
	{
		ElementalBurstWarningText2->SetRenderOpacity(NewOpacity);
	}
	if (IsValid(ElementalBurstWarningBG))
	{
		ElementalBurstWarningBG->SetRenderOpacity(NewOpacity);
	}
}

void UCharacterOverlay::SetMatchAnnouncement(const FString& Text)
{
	if (IsValid(MatchAnnouncementText))
	{
		MatchAnnouncementText->SetText(FText::FromString(Text));
		// 淡入淡出靠 RenderOpacity，前提控件本身可见；不依赖蓝图里的 Visibility 配置。
		MatchAnnouncementText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	// 连续触发时先清掉上一次残留的 Hold 定时器，否则旧的淡出会在新动画途中把透明度拉到 0。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MatchAnnouncementHoldTimerHandle);
	}

	// 从全透明重新播一遍：淡入 → 停留 2s → 淡出。
	MatchAnnouncementCurrentOpacity = 0.f;
	MatchAnnouncementTargetOpacity = 1.f;
	MatchAnnouncementPhase = EMatchAnnouncementPhase::EMAP_FadeIn;
	SetMatchAnnouncementOpacity(0.f);
}

void UCharacterOverlay::SetSpectateInfo(const FString& Text)
{
	if (!IsValid(SpectateInfoText)) return;

	if (Text.IsEmpty())
	{
		SpectateInfoText->SetVisibility(ESlateVisibility::Hidden);
	}
	else
	{
		SpectateInfoText->SetText(FText::FromString(Text));
		SpectateInfoText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UCharacterOverlay::StartMatchAnnouncementFadeOut()
{
	MatchAnnouncementTargetOpacity = 0.f;
	MatchAnnouncementPhase = EMatchAnnouncementPhase::EMAP_FadeOut;
}

void UCharacterOverlay::SetMatchAnnouncementOpacity(float NewOpacity)
{
	// 用成员记录当前值，插值起点不依赖控件是否有效。
	MatchAnnouncementCurrentOpacity = NewOpacity;

	if (IsValid(MatchAnnouncementText))
	{
		MatchAnnouncementText->SetRenderOpacity(NewOpacity);
	}
}
