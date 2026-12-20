
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Weapon/ElementBulletType.h"
#include "ElementAttachComponent.generated.h"


class AIceCube;
class ALumine;
class ALuminePlayerController;
class UElementReactionDataAsset;
class UNiagaraSystem;
class UNiagaraComponent;
class UMaterialInterface;
struct FElementReactionDefinition;

UCLASS()
class ELEMENTSHOOTER_API UElementAttachComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UElementAttachComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	
	void OnElementHit(ALuminePlayerController* AttackerPlayerController, EElementDamageType InComingElement, float BaseDamage);
	
	// 范围附着入口：与 OnElementHit 共用同一套"查表判定反应"逻辑，
	// 不再无脑覆盖目标身上已有的元素。bAllowReaction=false 用于爆发连锁的递归熔断。
	void AddElementAttach(EElementDamageType ElementType, ALuminePlayerController* AttackerPlayerController = nullptr,
		float BaseDamage = 0.f, bool bAllowReaction = true);
	
	void ClearAttachedElement();
	
	void ClearElementLocal();
	
	void DestroyIceCube();

	/** 清掉元素爆发 Niagara，各端本地执行；淘汰时由 Lumine 显式调用。 */
	void ClearElementBurstVFX();

	bool bIsElementImmune();

	FORCEINLINE EElementDamageType GetCurrentElement() const {return CurrentElement;}
	FORCEINLINE UNiagaraComponent* GetElementNiagaraComponent() const {return ElementNiagaraComponent;}
	FORCEINLINE float GetElementImmuneEndTime() const {return ElementImmuneEndTime;}
	FORCEINLINE bool GetIsLumineSlowedDown() const {return  bLumineSlowedDown;}
	FORCEINLINE float GetSlowedMaxWalkSpeed() const {return SlowedMaxWalkSpeed;}
	
	UPROPERTY(EditAnywhere, Category="Element Reaction")
	UElementReactionDataAsset* ReactionDataAsset;
	
	UPROPERTY(EditDefaultsOnly, Category="Element Reaction")
	float ElementAttachDuration = 3.f;
	
	// 元素反应后的免疫时长：放宽到 5s，避免高频混战中反应粘滞/反复触发。
	UPROPERTY(EditDefaultsOnly, Category="Element Reaction")
	float ReactionImmuneDuration = 5.f;

	// 爆发连锁的最大递归深度：范围附着触发的反应可能再附带范围附着，
	// 必须有上限，否则 4-6 人混战会指数级放大 RPC 与伤害，拖垮 Listen Server。
	UPROPERTY(EditDefaultsOnly, Category="Element Reaction")
	int32 MaxReactionChainDepth = 1;
	
	UPROPERTY(EditAnywhere, Category="Element Effects")
	TMap<EElementDamageType, UNiagaraSystem*> ElementToNiagaraMat;
	
	UPROPERTY(EditAnywhere, Category="Element Effects")
	TMap<EElementDamageType, UMaterialInterface*> ElementToOutlineMat;

	/** 元素爆发特效持续时间（秒）。 */
	UPROPERTY(EditDefaultsOnly, Category="Element Effects")
	float ElementBurstVFXDuration = 2.f;

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayElementHitVisual(EElementDamageType ElementType);

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_ClearElement();
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_ShowElementalBurstWarning(const FElementReactionDefinition& ReactionDefinition);
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayElementAttachSound(EElementDamageType ElementType);
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_ApplyElementSlow(float InSlowedSpeed, float InDuration);

	/** 元素爆发：在爆发角色身上播放 DataAsset 里的 VFXToPlay，持续 ElementBurstVFXDuration 后销毁。 */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayElementBurstVFX(const FElementReactionDefinition& ReactionDefinition);

protected:
	
	UPROPERTY(Replicated)
	EElementDamageType CurrentElement = EElementDamageType::EEDT_NONE;

private:
	
	void ExecuteReaction(const FElementReactionDefinition& Reaction,
		ALuminePlayerController* AttackerPlayerController, float BaseDamage, int32 CurrentChainDepth);

	// 共享的核心：对一次元素命中做"查表判定反应 or 普通附着"，OnElementHit 与 AddElementAttach 都走这里。
	// bAllowReaction=false 时即使查到反应也只做普通附着，用于连锁熔断。
	void ApplyElement(const EElementDamageType InComingElement, ALuminePlayerController* AttackerPlayerController,
		float BaseDamage, int32 CurrentChainDepth, bool bAllowReaction);
	
	void RestoreWalkSpeed();

	void StartElementAttach();
	void AttachElementHandleFinished();
	

	ALumine* GetOwnerLumine() const;
	ALuminePlayerController* GetOwnerLumineController() const;
	bool IsOwnerLocallyControlled() const;

	/** 元素枚举 → 中文名（用于爆发警告文本） */
	FString GetElementBurstDisplayName(const FElementReactionDefinition& ReactionDefinition) const;
	

	UPROPERTY()
	UNiagaraComponent* ElementNiagaraComponent;

	/** 元素爆发特效，与元素附着特效分离，避免附着切换时把爆发特效一起销毁。 */
	UPROPERTY()
	UNiagaraComponent* BurstNiagaraComponent = nullptr;

	FTimerHandle AttachElementHandle;
	FTimerHandle SlowTimerHandle;
	FTimerHandle BurstVFXTimerHandle;

	/** 减速前的 MaxWalkSpeed，服务器本地用（还原基准） */
	float WalkSpeedBeforeSlow = 0.f;

	/**
	 * 减速状态：由服务器权威写，复制到拥有者客户端。
	 * OnRep 里根据 bLumineSlowedDown 决定把本地 MaxWalkSpeed 设成减速值还是基准值。
	 */
	UPROPERTY(ReplicatedUsing=OnRep_LumineSlowedDown)
	bool bLumineSlowedDown = false;

	/** 减速后的目标速度（服务器算好复制下来），客户端还原时也靠它 */
	UPROPERTY(Replicated)
	float SlowedMaxWalkSpeed = 0.f;

	UFUNCTION()
	void OnRep_LumineSlowedDown();
	
	UPROPERTY(Replicated)
	float ElementImmuneEndTime = 0.f;
	
	UPROPERTY(EditAnywhere, Category="SFX")
	USoundBase* FireAttachedSound;
	
	UPROPERTY(EditAnywhere, Category="SFX")
	USoundBase* ElectricAttachedSound;
	
	UPROPERTY(EditAnywhere, Category="SFX")
	USoundBase* WaterAttachedSound;
	
	UPROPERTY(EditAnywhere, Category="SFX")
	USoundBase* IceAttachedSound;
	
	UPROPERTY(EditAnywhere, Category="VFX")
	TSubclassOf<AIceCube> IceCubeClass;
	
	UPROPERTY()
	AIceCube* IceCubeActor = nullptr;
};
