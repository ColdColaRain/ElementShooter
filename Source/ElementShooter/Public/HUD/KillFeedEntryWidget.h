#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KillFeedEntryWidget.generated.h"

class UTextBlock;

/**
 * 击杀播报的单条条目控件（C++ 逻辑类）。
 *
 * ★ 使用步骤（蓝图侧）：
 * 1. 新建 Widget Blueprint（例如 WBP_KillFeedEntry），父类选择 KillFeedEntryWidget。
 * 2. 在画布里摆放：
 *    - Border（可选，做背景；DrawAs = Border 九宫格，可随文字长度自适应宽度）
 *    - 一个 HorizontalBox 放三个 TextBlock：
 *      · AttackerText（必需）—— 击杀者名字，可单独设颜色
 *      · 中间随意放一个静态 TextBlock 写死 "淘汰了"（不需要绑定）
 *      · VictimText（必需）—— 被击杀者名字，可单独设颜色
 * 3. 在 WBP_HUD 里加一个 VerticalBox，命名为 KillFeedBox，右上角锚点，
 *    再在 LumineHUD 蓝图的 Details 里把 KillFeedEntryClass 设为这个 WBP。
 *
 * ★ 动画说明：
 * 渐入 / 停留 / 渐出完全由 C++ 驱动（透明度插值），
 * 不需要在蓝图里做任何 Widget Animation，条目动画结束后自己 RemoveFromParent。
 */
UCLASS()
class ELEMENTSHOOTER_API UKillFeedEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/**
	 * 由 ALumineHUD::AddKillFeedEntry 调用：
	 * 把服务器解析好的两个名字填进文本控件，然后自动开始渐入。
	 */
	void InitKillFeedEntry(const FString& AttackerName, const FString& VictimName);

protected:

	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// ========== 蓝图绑定的控件（WBP 里必须有同名控件） ==========

	/** 击杀者名字 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> AttackerText;

	/** 被击杀者名字 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> VictimText;
	
	/** 条目完全显示后的停留时长（秒），之后开始渐出 */
	UPROPERTY(EditAnywhere, Category = "KillFeed|动画")
	float HoldDuration = 4.f;

	/** 渐入 / 渐出各耗时多少秒 */
	UPROPERTY(EditAnywhere, Category = "KillFeed|动画")
	float FadeDuration = 0.25f;

private:

	/**
	 * 条目生命周期的三个阶段：
	 * FadeIn（渐入）→ Hold（停留，由定时器计时）→ FadeOut（渐出后自我移除）
	 */
	enum class EKillFeedPhase : uint8
	{
		FadeIn,
		Hold,
		FadeOut,
	};

	/** 停留时间到，切换到 FadeOut 阶段 */
	void StartFadeOut();

	EKillFeedPhase Phase = EKillFeedPhase::FadeIn;

	/** 当前阶段的透明度目标值（渐入 = 1，渐出 = 0），NativeTick 里向它插值 */
	float TargetOpacity = 1.f;

	/** Hold 阶段的定时器句柄（时间到就调 StartFadeOut） */
	FTimerHandle HoldTimerHandle;
};
