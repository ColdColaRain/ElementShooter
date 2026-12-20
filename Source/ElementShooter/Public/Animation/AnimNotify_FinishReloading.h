// FinishReloading: 换弹蒙太奇结束帧触发，把 CombatState 切回 Unoccupied 的 AnimNotify。

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AnimNotify_FinishReloading.generated.h"

/**
 * 换弹结束 Notify：
 * 插在 Reload 蒙太奇的换弹动作完成帧，把 CombatState 从 ECS_Reloading 切回
 * ECS_Unoccupied，让角色恢复开火 / 瞄准 / 再次换弹的能力。
 *
 * ★ 权威说明（重要）：
 * CombatState 是服务器复制的属性，而换弹蒙太奇在服务器与所有客户端都会播放
 * （服务器在 Server_Reload 里播，客户端在 OnRep_CombatState 里播），
 * 所以 Notify 会在每一台机器上触发。这里必须用 HasAuthority() 过滤：
 * 只有服务器真正修改状态，客户端等 OnRep_CombatState 复制同步——
 * 否则客户端本地改完，随后会被服务器迟到的复制值覆盖回来，产生竞态。
 *
 * 使用方法：打开 Reload 蒙太奇 → 在换弹动作完成的帧插入 Notify → 选择 Finish Reloading。
 */
UCLASS(meta = (DisplayName = "Finish Reloading"))
class ELEMENTSHOOTER_API UAnimNotify_FinishReloading : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAnimNotify_FinishReloading();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;
};
