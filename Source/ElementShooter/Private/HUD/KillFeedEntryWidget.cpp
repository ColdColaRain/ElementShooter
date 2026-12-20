#include "HUD/KillFeedEntryWidget.h"

#include "Components/TextBlock.h"
#include "TimerManager.h"

void UKillFeedEntryWidget::InitKillFeedEntry(const FString& AttackerName, const FString& VictimName)
{
	if (IsValid(AttackerText))
	{
		AttackerText->SetText(FText::FromString(AttackerName));
	}
	if (IsValid(VictimText))
	{
		VictimText->SetText(FText::FromString(VictimName));
	}
}

void UKillFeedEntryWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 被加进 KillFeedBox 的瞬间从全透明开始，之后在 NativeTick 里渐入
	Phase = EKillFeedPhase::FadeIn;
	TargetOpacity = 1.f;
	SetRenderOpacity(0.f);
}

void UKillFeedEntryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 只有渐入/渐出阶段需要每帧插值；Hold 阶段完全显示，不用管
	if (Phase != EKillFeedPhase::FadeIn && Phase != EKillFeedPhase::FadeOut)
	{
		return;
	}

	// 插值速度 = 1 / FadeDuration，保证整个渐变恰好耗时 FadeDuration 秒
	const float FadeSpeed = 1.f / FMath::Max(FadeDuration, KINDA_SMALL_NUMBER);
	const float NewOpacity = FMath::FInterpConstantTo(GetRenderOpacity(), TargetOpacity, InDeltaTime, FadeSpeed);
	SetRenderOpacity(NewOpacity);

	// 渐入完成 → 进入 Hold，起一个定时器，HoldDuration 秒后开始渐出
	if (Phase == EKillFeedPhase::FadeIn && NewOpacity >= TargetOpacity)
	{
		Phase = EKillFeedPhase::Hold;

		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				HoldTimerHandle,
				this,
				&UKillFeedEntryWidget::StartFadeOut,
				HoldDuration,
				false); // 只触发一次
		}
	}

	// 渐出完成 → 从视口移除自己，控件随后被 GC 回收，HUD 不需要操心
	if (Phase == EKillFeedPhase::FadeOut && NewOpacity <= TargetOpacity)
	{
		RemoveFromParent();
	}
}

void UKillFeedEntryWidget::StartFadeOut()
{
	Phase = EKillFeedPhase::FadeOut;
	TargetOpacity = 0.f;
}
