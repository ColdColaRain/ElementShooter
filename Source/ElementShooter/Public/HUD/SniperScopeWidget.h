#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SniperScopeWidget.generated.h"

class UImage;
class UTexture2D;


UCLASS()
class ELEMENTSHOOTER_API USniperScopeWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** 由 ALuminePlayerController::SetSniperScope 调用：true = 开镜正放，false = 松手倒放。 */
	void PlayScopeSequence(bool bZoomIn);

	/** 强制立即收起（死亡/换枪/丢枪调用）：不播倒放，直接隐藏。 */
	void ResetScope();

protected:

	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** 全屏显示开镜序列帧的 Image（WBP 里必须有同名控件） */
	UPROPERTY(meta = (BindWidget))
	UImage* ScopeImage;

	/** 开镜序列帧，按播放顺序填入 */
	UPROPERTY(EditAnywhere, Category = "SniperScope")
	TArray<UTexture2D*> ScopeFrames;

	/** 序列播放时长（秒）：12 帧在这段时间内播完。例：0.1 */
	UPROPERTY(EditAnywhere, Category = "SniperScope")
	float ZoomDuration = 0.1f;

	/**
	 * 空档时长（秒），与序列分离：
	 *   开镜 = 前 EmptyDelay 秒空档（镜不显示）→ 再播序列（ZoomDuration）；
	 *   松镜 = 先倒放序列（ZoomDuration）→ 后 EmptyDelay 秒空档 → 隐藏。
	 * 例：EmptyDelay=0.1、ZoomDuration=0.1 → 开镜/松镜各 0.2s。
	 */
	UPROPERTY(EditAnywhere, Category = "SniperScope")
	float EmptyDelay = 0.1f;

	/**
	 * 淡入淡出时长（秒），与序列同步：
	 *   正放时 Image 从透明淡到不透明、倒放时淡回透明，各耗时 FadeDuration。
	 * 例：Duration=0.1 就淡入 0.1s。默认与 ZoomDuration 一致。
	 */
	UPROPERTY(EditAnywhere, Category = "SniperScope")
	float FadeDuration = 0.1f;

private:

	/** 播放阶段 */
	enum class EScopePhase : uint8
	{
		Hidden,        // 隐藏，不显示镜
		ZoomInDelay,   // 开镜空档：等待 EmptyDelay，镜不显示
		ZoomingIn,     // 正放：0 → 1
		Hold,          // 保持末帧（完全开镜）
		ZoomingOut,    // 倒放：当前进度 → 0
		ZoomOutDelay   // 松镜空档：序列已倒放完，等待 EmptyDelay 后才隐藏
	};

	/** 当前空档阶段已经过的时间 */
	float EmptyElapsed = 0.f;

	/** 把当前进度映射到帧索引并刷新 Image；只在帧变化时才 SetBrush */
	void RefreshFrame();

	EScopePhase Phase = EScopePhase::Hidden;

	/** 当前序列进度，0 = 未开镜，1 = 完全开镜 */
	float ScopeProgress = 0.f;

	/** 当前不透明度（0=全透明，1=不透明），淡入淡出用 */
	float FadeAlpha = 0.f;

	/** 把 FadeAlpha 应用到 Image 的 RenderOpacity；只在值变化时调用 */
	void ApplyFade();

	/** 上一帧的索引，用来避免重复设置同一张纹理 */
	int32 LastFrameIndex = INDEX_NONE;
};
