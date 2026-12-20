
#include "HUD/SniperScopeWidget.h"

#include "Components/Image.h"

void USniperScopeWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 初始隐藏：Widget 常驻视口顶层，但不显示镜，也不拦截鼠标（开镜时仍要能 Look）。
	Phase = EScopePhase::Hidden;
	ScopeProgress = 0.f;
	FadeAlpha = 0.f;
	LastFrameIndex = INDEX_NONE;
	EmptyElapsed = 0.f;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (IsValid(ScopeImage))
	{
		ScopeImage->SetVisibility(ESlateVisibility::Hidden);
		// 初始全透明，避免第一次开镜首帧闪一下上一张图。
		ApplyFade();
	}
}

void USniperScopeWidget::PlayScopeSequence(bool bZoomIn)
{
	if (ScopeFrames.Num() == 0) return;

	if (bZoomIn)
	{
		// 开镜：先进入空档阶段（镜不显示），EmptyDelay 到点后才开始正放序列。
		if (Phase == EScopePhase::Hidden || Phase == EScopePhase::ZoomOutDelay)
		{
			Phase = EScopePhase::ZoomInDelay;
			EmptyElapsed = 0.f;
			// 每次开镜都从全透明起步，确保正放时是淡入而不是直接跳出来。
			FadeAlpha = 0.f;
			// 空档期间镜保持隐藏。
			if (IsValid(ScopeImage))
			{
				ScopeImage->SetVisibility(ESlateVisibility::Hidden);
				ApplyFade();
			}
		}
		// ZoomingOut 中途重新按下：直接接管为正放，从当前进度继续（不再走空档）。
		else if (Phase == EScopePhase::ZoomingOut)
		{
			Phase = EScopePhase::ZoomingIn;
		}
		// ZoomingIn / Hold / ZoomInDelay 已经是开镜方向，不重复处理。
	}
	else
	{
		// 松镜：立即从当前进度倒放，倒放完再走 EmptyDelay 空档。
		if (Phase == EScopePhase::ZoomingIn || Phase == EScopePhase::Hold)
		{
			Phase = EScopePhase::ZoomingOut;
		}
		// 开镜空档还没播就松手：直接收起，没有镜可倒放。
		else if (Phase == EScopePhase::ZoomInDelay)
		{
			ResetScope();
		}
		// ZoomingOut / ZoomOutDelay / Hidden 不处理。
	}
}

void USniperScopeWidget::ResetScope()
{
	Phase = EScopePhase::Hidden;
	ScopeProgress = 0.f;
	FadeAlpha = 0.f;
	LastFrameIndex = INDEX_NONE;
	EmptyElapsed = 0.f;
	if (IsValid(ScopeImage))
	{
		ScopeImage->SetVisibility(ESlateVisibility::Hidden);
		// 强制收起也回到全透明，下次开镜从 0 淡入。
		ApplyFade();
	}
}

void USniperScopeWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 空档阶段：只计时，不播序列、不显示镜。
	if (Phase == EScopePhase::ZoomInDelay)
	{
		EmptyElapsed += InDeltaTime;
		if (EmptyElapsed >= EmptyDelay)
		{
			// 空档结束 → 显示镜并从第 0 帧开始正放。
			Phase = EScopePhase::ZoomingIn;
			if (IsValid(ScopeImage))
			{
				ScopeImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
		}
		return;
	}

	if (Phase == EScopePhase::ZoomOutDelay)
	{
		EmptyElapsed += InDeltaTime;
		if (EmptyElapsed >= EmptyDelay)
		{
			// 松镜空档结束 → 彻底隐藏。
			ResetScope();
		}
		return;
	}

	if (Phase != EScopePhase::ZoomingIn && Phase != EScopePhase::ZoomingOut) return;

	// 恒定速度推进进度：整个序列恰好耗时 ZoomDuration 秒。
	const float Speed = 1.f / FMath::Max(ZoomDuration, KINDA_SMALL_NUMBER);

	if (Phase == EScopePhase::ZoomingIn)
	{
		ScopeProgress = FMath::Clamp(ScopeProgress + InDeltaTime * Speed, 0.f, 1.f);
		RefreshFrame();

		// 正放同步淡入：FadeDuration 秒内从全透明升到不透明。
		FadeAlpha = FMath::Clamp(FadeAlpha + InDeltaTime / FMath::Max(FadeDuration, KINDA_SMALL_NUMBER), 0.f, 1.f);
		ApplyFade();

		if (ScopeProgress >= 1.f)
		{
			// 到达末帧 → 保持（静态图）。淡入补到完全不透明，防止时长不一致时残留半透明。
			FadeAlpha = 1.f;
			ApplyFade();
			Phase = EScopePhase::Hold;
		}
	}
	else
	{
		ScopeProgress = FMath::Clamp(ScopeProgress - InDeltaTime * Speed, 0.f, 1.f);
		RefreshFrame();

		// 倒放同步淡出：FadeDuration 秒内从不透明降到全透明。
		FadeAlpha = FMath::Clamp(FadeAlpha - InDeltaTime / FMath::Max(FadeDuration, KINDA_SMALL_NUMBER), 0.f, 1.f);
		ApplyFade();

		if (ScopeProgress <= 0.f)
		{
			// 倒放完成 → 淡出也补到底，进入松镜空档，空档走完才隐藏。
			FadeAlpha = 0.f;
			ApplyFade();
			Phase = EScopePhase::ZoomOutDelay;
			EmptyElapsed = 0.f;
		}
	}
}

void USniperScopeWidget::RefreshFrame()
{
	if (!IsValid(ScopeImage) || ScopeFrames.Num() == 0) return;

	const int32 LastIndex = ScopeFrames.Num() - 1;
	const int32 FrameIndex = FMath::Clamp(FMath::FloorToInt(ScopeProgress * LastIndex), 0, LastIndex);

	// 只在帧索引变化时才切纹理，避免每帧触发 Slate 重建。
	if (FrameIndex == LastFrameIndex) return;
	LastFrameIndex = FrameIndex;

	if (UTexture2D* Frame = ScopeFrames[FrameIndex])
	{
		ScopeImage->SetBrushFromTexture(Frame);
	}
}

void USniperScopeWidget::ApplyFade()
{
	// 用 RenderOpacity 做淡入淡出，不改 Brush 颜色，避免和切帧冲突。
	if (!IsValid(ScopeImage)) return;
	ScopeImage->SetRenderOpacity(FadeAlpha);
}
