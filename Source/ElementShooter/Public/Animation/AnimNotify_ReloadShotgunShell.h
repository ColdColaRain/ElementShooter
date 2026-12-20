// ReloadShotgunShell: 霰弹枪逐发装填 Notify。放在 ShotgunReload section 的每一次"塞弹"动作帧上。
// 每触发一次，让服务器给弹匣装一发；装满 / 备弹耗尽时立即收尾并停止蒙太奇。

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AnimNotify_ReloadShotgunShell.generated.h"

/**
 * 霰弹枪逐发装填 Notify：
 * 插在 Reload 蒙太奇 ShotgunReload section 的每一个"塞一发"动作帧上。
 * 每经过一个 Notify 就往弹匣里装一发（由服务器权威结算，见 UCombatComponent::ReloadOneShell）。
 *
 * ★ 权威说明：Notify 在服务器和所有客户端都会触发，但弹药是复制属性、只有服务器能改，
 *   所以这里不直接改弹药，只转交 CombatComponent::ReloadOneShell，由它在内部做 HasAuthority 过滤。
 *
 * 使用方法：打开 Reload 蒙太奇 → ShotgunReload section → 在每个装弹动作帧插入本 Notify，
 *   数量建议 >= 弹匣容量（MagCapacity），这样装满时会被 ReloadOneShell 提前收尾，剩余 Notify 不再执行。
 */
UCLASS(meta = (DisplayName = "Reload Shotgun Shell"))
class ELEMENTSHOOTER_API UAnimNotify_ReloadShotgunShell : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAnimNotify_ReloadShotgunShell();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;
};
