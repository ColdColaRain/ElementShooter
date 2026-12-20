#include "Animation/AnimNotify_EliminateDissolve.h"

#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

UAnimNotify_EliminateDissolve::UAnimNotify_EliminateDissolve()
{
	// 蒙太奇在动画编辑器里预览时不触发特效
	// bShouldFireInEditor 仅在 WITH_EDITORONLY_DATA 下存在，打包构建必须用守卫包裹
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = false;
#endif
}

FString UAnimNotify_EliminateDissolve::GetNotifyName_Implementation() const
{
	return TEXT("Eliminate Dissolve FX");
}

void UAnimNotify_EliminateDissolve::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	if (!IsValid(MeshComp) || !IsValid(MeshComp->GetOwner()) || !IsValid(DissolveSystem))
	{
		return;
	}

	// 只在游戏世界（PIE / Standalone / 打包版）触发，动画编辑器预览不触发
	UWorld* World = MeshComp->GetWorld();
	if (!IsValid(World) || !World->IsGameWorld())
	{
		return;
	}

	// 1. 把 Niagara 系统挂到正在播放死亡动画的网格体上，播放完自动销毁
	UNiagaraComponent* NiagaraComp = UNiagaraFunctionLibrary::SpawnSystemAttached(DissolveSystem,
		MeshComp, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator, 
		EAttachLocation::SnapToTarget, true);

	if (!IsValid(NiagaraComp))
	{
		return;
	}

	// 2. 把 Skeletal Mesh 发射器的采样源覆盖为该网格体组件：
	//    粒子采样的是正在播放死亡动画的蒙皮姿态，而不是参考姿态
	UNiagaraFunctionLibrary::OverrideSystemUserVariableSkeletalMeshComponent(
		NiagaraComp, MeshUserParameter.ToString(), MeshComp);

	UE_LOG(LogTemp, Log, TEXT("[EliminateDissolve] FX spawned on %s"), *GetNameSafe(MeshComp->GetOwner()));

	// 3. 延迟隐藏真网格体，让粒子先"贴"在身体上，随后视觉由粒子接管
	//    注意：bPropagateToChildren 必须为 false —— Niagara 系统挂在该网格体上，
	//    若传播给子组件会把特效一起隐藏（表现为特效瞬间消失）
	if (bHideMesh)
	{
		if (HideMeshDelay > 0.f)
		{
			FTimerHandle HideHandle;
			World->GetTimerManager().SetTimer(
				HideHandle,
				FTimerDelegate::CreateWeakLambda(MeshComp, [MeshComp]()
				{
					if (IsValid(MeshComp))
					{
						MeshComp->SetVisibility(false, /*bPropagateToChildren*/ false);
					}
				}),
				HideMeshDelay,
				/*bLoop*/ false);
		}
		else
		{
			MeshComp->SetVisibility(false, /*bPropagateToChildren*/ false);
		}
	}
}
