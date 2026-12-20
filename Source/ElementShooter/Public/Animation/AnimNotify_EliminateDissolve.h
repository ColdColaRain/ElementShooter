// EliminateDissolve: 死亡时让网格体化作 Niagara 粒子消散的 AnimNotify。

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AnimNotify_EliminateDissolve.generated.h"

class UNiagaraSystem;

/**
 * 死亡消散特效 Notify：
 * 1. 把 Niagara 系统（含 Skeletal Mesh 发射器）挂到正在播放死亡动画的网格体上；
 * 2. 将发射器的采样源覆盖为该网格体组件，粒子跟随蒙皮（死亡动作）姿态；
 * 3. 延迟片刻后隐藏真网格体，视觉由粒子接管，形成"身体化尘消散"。
 *
 * 使用方法：把本 Notify 插入 Eliminated 蒙太奇的消散起始帧，
 * 蒙太奇在服务器与所有客户端上都会播放，因此各端自动同步触发，无需额外 RPC。
 */
UCLASS(meta = (DisplayName = "Eliminate Dissolve FX"))
class ELEMENTSHOOTER_API UAnimNotify_EliminateDissolve : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAnimNotify_EliminateDissolve();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;

private:
	/** 消散用 Niagara 系统（Skeletal Mesh 发射器模板，如 NS_Lumine_Teleport_Out） */
	UPROPERTY(EditAnywhere, Category = "Dissolve FX")
	TObjectPtr<UNiagaraSystem> DissolveSystem;

	/**
	 * Niagara 中 Skeletal Mesh 发射器"网格体用户参数"的名字。
	 * 需要在 Niagara 系统里创建同名 User 参数（Skeletal Mesh 类型）并在发射器里选中它；
	 * 若 NS 未定义该参数，此调用自动无效，发射器会退回使用"默认网格体"（参考姿态采样）。
	 */
	UPROPERTY(EditAnywhere, Category = "Dissolve FX")
	FName MeshUserParameter = FName("User.Mesh");

	/** 触发后延迟多少秒隐藏真网格体（让粒子先"长"在身体上） */
	UPROPERTY(EditAnywhere, Category = "Dissolve FX", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float HideMeshDelay = 0.15f;

	/** 是否隐藏真网格体 */
	UPROPERTY(EditAnywhere, Category = "Dissolve FX")
	bool bHideMesh = true;
};
