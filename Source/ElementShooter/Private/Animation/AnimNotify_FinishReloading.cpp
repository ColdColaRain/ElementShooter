#include "Animation/AnimNotify_FinishReloading.h"

#include "Character/Lumine.h"
#include "Component/CombatComponent.h"
#include "Weapon/Weapon.h"
#include "PlayerController/LuminePlayerController.h"

UAnimNotify_FinishReloading::UAnimNotify_FinishReloading()
{
	// 动画编辑器预览时不触发（与 AnimNotify_EliminateDissolve 保持一致）
	// bShouldFireInEditor 仅在 WITH_EDITORONLY_DATA 下存在，打包构建必须用守卫包裹
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = false;
#endif
}

FString UAnimNotify_FinishReloading::GetNotifyName_Implementation() const
{
	return TEXT("Finish Reloading");
}

void UAnimNotify_FinishReloading::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	if (!IsValid(MeshComp) || !IsValid(MeshComp->GetOwner()))
	{
		return;
	}

	// 蒙太奇播在角色的网格体上，Owner 就是 ALumine；
	// 换弹动作只属于角色，其他 Actor 的网格体不处理
	ALumine* Lumine = Cast<ALumine>(MeshComp->GetOwner());
	if (!IsValid(Lumine) || !IsValid(Lumine->GetCombatComponent()))
	{
		return;
	}

	// 权威过滤：Notify 在所有播放蒙太奇的机器上都会触发，
	// 只有服务器有权修改复制的 CombatState，客户端等待 OnRep_CombatState 同步
	if (!Lumine->HasAuthority())
	{
		return;
	}

	UCombatComponent* CombatComponent = Lumine->GetCombatComponent();

	// 霰弹枪走逐发装填（AnimNotify_ReloadShotgunShell）：弹药由 ReloadOneShell 每帧装一发，
	// 收尾也由它调 FinishReload。这里若再一次性加满会造成弹药翻倍，所以直接让路。
	// 注意：即使让路，霰弹枪若因故走到这个 Notify，状态收尾由 ReloadOneShell 的满额判定负责，
	// 不会卡在 Reloading；若真卡住，OnRep / 打断路径也会纠正。
	if (IsValid(CombatComponent->EquippedWeapon) &&
		CombatComponent->EquippedWeapon->WeaponType == EWeaponType::EWT_Shotgun)
	{
		return;
	}

	CombatComponent->SetCombatState(ECombatState::ECS_Unoccupied);
	int32 ReloadAmount = CombatComponent->AmountToReload();
	CombatComponent->EquippedWeapon->TotalAmmo -= ReloadAmount;
	CombatComponent->EquippedWeapon->AddAmmo(ReloadAmount); 
	ALuminePlayerController* LocalController = Cast<ALuminePlayerController>(Lumine->Controller);
	if (IsValid(LocalController))
	{
		LocalController->SetHUDWeaponTotalAmmo(CombatComponent->EquippedWeapon->TotalAmmo);
	}
	
}
