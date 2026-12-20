#include "Animation/AnimNotify_ReloadShotgunShell.h"

#include "Character/Lumine.h"
#include "Component/CombatComponent.h"

UAnimNotify_ReloadShotgunShell::UAnimNotify_ReloadShotgunShell()
{
	// 动画编辑器预览时不触发（与 FinishReloading / EliminateDissolve 保持一致）
	// bShouldFireInEditor 仅在 WITH_EDITORONLY_DATA 下存在，打包构建必须用守卫包裹
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = false;
#endif
}

FString UAnimNotify_ReloadShotgunShell::GetNotifyName_Implementation() const
{
	return TEXT("Reload Shotgun Shell");
}

void UAnimNotify_ReloadShotgunShell::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	if (!IsValid(MeshComp) || !IsValid(MeshComp->GetOwner()))
	{
		return;
	}

	// 蒙太奇播在角色的网格体上，Owner 就是 ALumine。
	ALumine* Lumine = Cast<ALumine>(MeshComp->GetOwner());
	if (!IsValid(Lumine) || !IsValid(Lumine->GetCombatComponent()))
	{
		return;
	}

	// 权威过滤 / 逐发结算全部交给组件：Notify 在所有机器触发，只有服务器能改复制的弹药属性。
	// 这样客户端不会重复加弹，也不会和服务器晚到的复制值产生竞态。
	Lumine->GetCombatComponent()->ReloadOneShell();
}
