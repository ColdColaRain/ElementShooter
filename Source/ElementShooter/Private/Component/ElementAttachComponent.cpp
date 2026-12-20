
#include "Component/ElementAttachComponent.h"

#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

#include "Character/Lumine.h"
#include "Component/CombatComponent.h"
#include "PlayerController/LuminePlayerController.h"
#include "Weapon/ElementBullet.h"
#include "ElementReaction/ElementReactionDataAsset.h"
#include "ElementReaction/ElementReactionProperties.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Props/IceCube.h"


UElementAttachComponent::UElementAttachComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	
}


void UElementAttachComponent::BeginPlay()
{
	Super::BeginPlay();

}


void UElementAttachComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                            FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	
}


void UElementAttachComponent::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UElementAttachComponent, CurrentElement);
	DOREPLIFETIME(UElementAttachComponent, ElementImmuneEndTime);
	DOREPLIFETIME(UElementAttachComponent, bLumineSlowedDown);
	DOREPLIFETIME(UElementAttachComponent, SlowedMaxWalkSpeed);
}



void UElementAttachComponent::OnElementHit(ALuminePlayerController* AttackerPlayerController,
                                            EElementDamageType InComingElement, float BaseDamage)
{
	// Only runs on the server. 免疫逻辑统一收敛到 ApplyElement：免疫期内仍允许附着新元素，
	// 只是不再触发反应，避免"打上去完全没反应"的体感。
	ApplyElement(InComingElement, AttackerPlayerController, BaseDamage, /*CurrentChainDepth*/0, /*bAllowReaction*/true);
}

void UElementAttachComponent::ApplyElement(const EElementDamageType InComingElement,
                                            ALuminePlayerController* AttackerPlayerController, float BaseDamage,
                                            int32 CurrentChainDepth, bool bAllowReaction)
{
	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine) || !OwnerLumine->HasAuthority()) return;
	if (InComingElement == EElementDamageType::EEDT_NONE) return;

	// 免疫期内：不触发新反应，但照常附着新元素（刷新图标/特效），保证打击反馈。
	const bool bImmune = bIsElementImmune();

	FElementReactionDefinition* Reaction = nullptr;
	if (!bImmune && bAllowReaction && IsValid(ReactionDataAsset))
	{
		Reaction = ReactionDataAsset->FindReaction(CurrentElement, InComingElement);
	}

	if (Reaction)
	{
		ExecuteReaction(*Reaction, AttackerPlayerController, BaseDamage, CurrentChainDepth);

		// 元素爆发警告。
		Multicast_ShowElementalBurstWarning(*Reaction);

		// 元素爆发特效：在爆发角色身上播放 DataAsset 配置的 Niagara，各端各自计时销毁。
		Multicast_PlayElementBurstVFX(*Reaction);

		// 元素反应会"消耗"掉附着的旧元素，进入免疫状态。清元素时一并掐掉旧的附着定时器，
		// 防止上一轮残留的 AttachElementHandle 到期后误清掉新挂的元素。
		ClearAttachedElement();
		return;
	}

	// 没触发反应（无配方 / 免疫中 / 连锁熔断）：正常附着新元素。
	CurrentElement = InComingElement;
	Multicast_PlayElementAttachSound(CurrentElement);
	StartElementAttach();

	Multicast_PlayElementHitVisual(InComingElement);
}

void UElementAttachComponent::ExecuteReaction(const FElementReactionDefinition& Reaction,
                                              ALuminePlayerController* AttackerPlayerController, float BaseDamage,
                                              int32 CurrentChainDepth)
{
	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine)) return;

	// 反应造成的伤害归属给攻击者；DamageCauser用攻击者的Pawn。
	AController* InstigatedBy = AttackerPlayerController;
	AActor* DamageCauser = IsValid(AttackerPlayerController) ? AttackerPlayerController->GetPawn() : nullptr;

	// 用基类 UDamageType 而不是 UElementBullet：
	// 让Receive_PointDamage里的Cast<UElementBullet>失败，避免反应伤害再次触发元素逻辑导致递归。
	TSubclassOf<UDamageType> PlainDamageType = UDamageType::StaticClass();

	// 1. 伤害倍率：在基础伤害之外追加差额，保持"基础伤害仍由子弹本身结算"。
	if (Reaction.DamageBonus > 0.f)
	{
		UGameplayStatics::ApplyPointDamage(OwnerLumine, Reaction.DamageBonus, FVector::ZeroVector,
			FHitResult(), InstigatedBy, DamageCauser, PlainDamageType);
	}

	// 2. 范围伤害：以被击中者为中心，对半径内其他角色施加衰减后的伤害（不含自己）。
	if (Reaction.DamageBonus > 0.f && Reaction.DamageRadius > 0.f && Reaction.RadialBonusDamageFalloff > 0.f)
	{
		float ApplyFalloffDamage = Reaction.DamageBonus * Reaction.RadialBonusDamageFalloff;
		const FVector Origin = OwnerLumine->GetActorLocation();
		TArray<AActor*> FoundActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALumine::StaticClass(), FoundActors);
		for (AActor* Actor : FoundActors)
		{
			// 目标可能在遍历中大概率已死亡/待销毁，逐个校验；友军伤害还是敌方过滤交给伤害管线。
			if (!IsValid(Actor) || Actor == OwnerLumine) continue;
			ALumine* TargetLumine = Cast<ALumine>(Actor);
			if (!IsValid(TargetLumine) || TargetLumine->bEliminated()) continue;
			if (FVector::Dist(Actor->GetActorLocation(), Origin) > Reaction.DamageRadius) continue;

			UGameplayStatics::ApplyPointDamage(Actor, ApplyFalloffDamage, FVector::ZeroVector,
				FHitResult(), InstigatedBy, DamageCauser, PlainDamageType);
		}
	}

	// 3. 减速：服务器算好目标速度，走组播 RPC 下发到所有端（含服务器自己）各自应用。
	if (Reaction.SlowPercent > 0.f && Reaction.Duration > 0.f)
	{
		if (UCharacterMovementComponent* MoveComp = OwnerLumine->GetCharacterMovement())
		{
			// 基准取「当前应有的正常速度」：原地不动时是 BaseWalkSpeed，瞄准中是 AimWalkSpeed。
			// 用 CombatComponent 的统一裁决，避免拿错减速中的速度当基准。
			UCombatComponent* CombatComp = OwnerLumine->GetCombatComponent();
			WalkSpeedBeforeSlow = IsValid(CombatComp) ? CombatComp->GetNormalMaxWalkSpeed() : MoveComp->MaxWalkSpeed;

			const float Scale = 1.f - FMath::Clamp(Reaction.SlowPercent, 0.f, 1.f);
			SlowedMaxWalkSpeed = WalkSpeedBeforeSlow * Scale;
			
			// 特例执行：当触发"冻结"（Ice+Water）的时候，需要在Lumine的插槽上生成SM。
			if (Reaction.ElementalBurstName == FString(TEXT("冻结")) && IsValid(IceCubeClass))
			{
				UWorld* World = GetWorld();
				USkeletalMeshComponent* Mesh = OwnerLumine->GetMesh();
				if (IsValid(World) && IsValid(Mesh))
				{
					DestroyIceCube(); // 防重复冻结：销毁并置空旧冰块

					IceCubeActor = World->SpawnActor<AIceCube>(IceCubeClass, OwnerLumine->GetActorTransform());
					if (IsValid(IceCubeActor))
					{
						IceCubeActor->SetOwner(OwnerLumine);
						const USkeletalMeshSocket* IceCubeSocket = Mesh->GetSocketByName(FName("ice_cube_socket"));
						if (IceCubeSocket)
						{
							IceCubeSocket->AttachActor(IceCubeActor, Mesh);
						}
					}
				}
			}
				
			Multicast_ApplyElementSlow(SlowedMaxWalkSpeed, Reaction.Duration);
		}
	}

	// 4. 附加范围元素附着：给半径内其他角色挂上新元素。
	const bool bAllowChain = CurrentChainDepth < MaxReactionChainDepth;
	if (Reaction.ApplyRangeElementAttach != EElementDamageType::EEDT_NONE && Reaction.DamageRadius > 0.f)
	{
		const FVector Origin = OwnerLumine->GetActorLocation();
		TArray<AActor*> FoundActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALumine::StaticClass(), FoundActors);
		for (AActor* Actor : FoundActors)
		{
			if (!IsValid(Actor) || Actor == OwnerLumine) continue;
			if (FVector::Dist(Actor->GetActorLocation(), Origin) > Reaction.DamageRadius) continue;

			ALumine* TargetLumine = Cast<ALumine>(Actor);
			if (!IsValid(TargetLumine) || TargetLumine->bEliminated()) continue;

			// 获取范围内 Lumine 的 ElementComp：走统一入口，先查表判定反应再决定是爆发还是附着，
			// 不再无脑覆盖目标身上已有的元素。
			UElementAttachComponent* TargetComp = TargetLumine->GetElementAttachComponent();
			if (IsValid(TargetComp))
			{
				TargetComp->ApplyElement(Reaction.ApplyRangeElementAttach, AttackerPlayerController,
					BaseDamage, CurrentChainDepth + 1, bAllowChain);
			}
		}
	}

	// 执行完元素爆发，设定免疫时间戳（统一使用复制属性，服务器权威）。
	if (UWorld* World = GetWorld())
	{
		ElementImmuneEndTime = World->GetTimeSeconds() + ReactionImmuneDuration;
	}
}


void UElementAttachComponent::Multicast_ApplyElementSlow_Implementation(float InSlowedSpeed, float InDuration)
{
	// 服务器和所有客户端都会执行：各端本地标记减速 + 应用速度 + 各自计时还原。
	// bLumineSlowedDown 必须在每个端本地都为 true，因为 CombatComponent::SetAiming 的减速锁定读的是它。
	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine)) return;
	UCharacterMovementComponent* MoveComp = OwnerLumine->GetCharacterMovement();
	if (!IsValid(MoveComp)) return;

	// 直接在ElementComponent里面设置移速。
	bLumineSlowedDown = true;
	SlowedMaxWalkSpeed = InSlowedSpeed;
	MoveComp->MaxWalkSpeed = InSlowedSpeed;

	// 各端各自计时还原，不依赖服务器计时器跨端同步。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(SlowTimerHandle, this,
			&UElementAttachComponent::RestoreWalkSpeed, InDuration, false);
	}
}

void UElementAttachComponent::RestoreWalkSpeed()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SlowTimerHandle);
	}

	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine)) return;
	if (UCharacterMovementComponent* MoveComp = OwnerLumine->GetCharacterMovement())
	{
		// 还原到「当前应有的正常速度」，而不是减速前缓存的基准（期间可能已切瞄准态）。
		UCombatComponent* CombatComp = OwnerLumine->GetCombatComponent();
		MoveComp->MaxWalkSpeed = IsValid(CombatComp) ? CombatComp->GetNormalMaxWalkSpeed() : WalkSpeedBeforeSlow;

	}
	WalkSpeedBeforeSlow = 0.f;
	bLumineSlowedDown = false;
	
	// 用既有的恢复速度的函数，Destroy一直被附着的IceCube。
	if (IsValid(IceCubeActor))
	{
		DestroyIceCube();
	}
}

void UElementAttachComponent::OnRep_LumineSlowedDown()
{
	// 减速已改由 Multicast_ApplyElementSlow RPC 在各端本地应用，这里只做冗余兜底：
	// 若复制属性恰好下发（值由 RPC 同步，通常一致），保证本地速度不落后。
	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine)) return;
	UCharacterMovementComponent* MoveComp = OwnerLumine->GetCharacterMovement();
	if (!IsValid(MoveComp)) return;

	if (bLumineSlowedDown)
	{
		MoveComp->MaxWalkSpeed = SlowedMaxWalkSpeed;
	}
	else
	{
		UCombatComponent* CombatComp = OwnerLumine->GetCombatComponent();
		if (IsValid(CombatComp))
		{
			MoveComp->MaxWalkSpeed = CombatComp->GetNormalMaxWalkSpeed();
		}
	}
}


void UElementAttachComponent::AddElementAttach(EElementDamageType ElementType,
                                              ALuminePlayerController* AttackerPlayerController,
                                              float BaseDamage, bool bAllowReaction)
{
	// 与 OnElementHit 共用同一套判定：先查表看目标身上已有元素能否与进入元素反应，
	// 能反应就走爆发，否则才普通附着。杜绝"直接覆盖已有元素而不触发反应"的老 bug。
	ApplyElement(ElementType, AttackerPlayerController, BaseDamage, /*CurrentChainDepth*/0, bAllowReaction);
}



void UElementAttachComponent::StartElementAttach()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(AttachElementHandle, this,
			&UElementAttachComponent::AttachElementHandleFinished, ElementAttachDuration, false);
	}
}


void UElementAttachComponent::AttachElementHandleFinished()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AttachElementHandle);
	}

	// 超时清理由服务器发起，走组播让所有端一起清。
	ClearAttachedElement();
}


void UElementAttachComponent::ClearAttachedElement()
{
	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine) || !OwnerLumine->HasAuthority()) return;

	// 掐掉残留的附着定时器：否则反应清元素后，上一轮的 AttachElementHandle 到期会
	// 再次 Clear，可能误清掉之后新挂上的元素。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AttachElementHandle);
	}

	CurrentElement = EElementDamageType::EEDT_NONE;

	Multicast_ClearElement();
}


void UElementAttachComponent::ClearElementLocal()
{
	// 角色被淘汰的时候，客户端自己调用。
	CurrentElement = EElementDamageType::EEDT_NONE;

	if (IsValid(ElementNiagaraComponent))
	{
		ElementNiagaraComponent->Deactivate();
	}

	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine)) return;

	// 恢复默认轮廓高亮。
	OwnerLumine->SetOverlayOutlineEnable(true);

	// HUD 图标只在本地控制端清。
	if (IsOwnerLocallyControlled())
	{
		if (ALuminePlayerController* PC = GetOwnerLumineController())
		{
			PC->SetElementIcon(EElementDamageType::EEDT_NONE);
		}
	}
}

void UElementAttachComponent::DestroyIceCube()
{
	if (IsValid(IceCubeActor))
	{
		IceCubeActor->Destroy();
		IceCubeActor = nullptr;
	}
}

void UElementAttachComponent::Multicast_PlayElementHitVisual_Implementation(EElementDamageType ElementType)
{
	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine)) return;
	USkeletalMeshComponent* Mesh = OwnerLumine->GetMesh();
	if (!IsValid(Mesh)) return;

	// 换元素时先销毁上一个 Niagara，避免多个元素特效叠加。
	if (IsValid(ElementNiagaraComponent))
	{
		ElementNiagaraComponent->DestroyComponent();
		ElementNiagaraComponent = nullptr;
	}

	UNiagaraSystem** FoundNiagara = ElementToNiagaraMat.Find(ElementType);
	UNiagaraSystem* NiagaraToPlay = FoundNiagara ? *FoundNiagara : nullptr;
	if (IsValid(NiagaraToPlay))
	{
		ElementNiagaraComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
			NiagaraToPlay, Mesh, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator,
			EAttachLocation::SnapToTarget, false);
	}

	// 轮廓材质。
	UMaterialInterface** FoundOutline = ElementToOutlineMat.Find(ElementType);
	UMaterialInterface* OutlineToSet = FoundOutline ? *FoundOutline : nullptr;
	Mesh->SetOverlayMaterial(OutlineToSet);

	// HUD 图标 + 受击警示：只在本地控制端更新。
	if (IsOwnerLocallyControlled())
	{
		if (ALuminePlayerController* PC = GetOwnerLumineController())
		{
			PC->SetElementIcon(ElementType);
			PC->SetHitImageOpacity(1.f, ElementType);
		}
	}
}


void UElementAttachComponent::Multicast_ClearElement_Implementation()
{
	ClearElementLocal();
}


void UElementAttachComponent::Multicast_PlayElementAttachSound_Implementation(EElementDamageType ElementType)
{
	// 组播 RPC 可能晚于角色销毁/淘汰到达：GetOwnerLumine() 可能已为 null，
	// 旧代码直接 ->GetActorLocation() 会空指针崩溃（人多时死亡频繁，命中概率高）。
	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine)) return;

	USoundBase* AttachedSound = nullptr;
	switch (ElementType)
	{
	case EElementDamageType::EEDT_FIRE:
		AttachedSound = FireAttachedSound;
		break;
	case EElementDamageType::EEDT_ELECTRIC:
		AttachedSound = ElectricAttachedSound;
		break;
	case EElementDamageType::EEDT_WATER:
		AttachedSound = WaterAttachedSound;
		break;
	case EElementDamageType::EEDT_ICE:
		AttachedSound = IceAttachedSound;
		break;
	default:
		break;
	}
	if (IsValid(AttachedSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, AttachedSound, OwnerLumine->GetActorLocation(), FRotator::ZeroRotator);
	}
}



ALumine* UElementAttachComponent::GetOwnerLumine() const
{
	return Cast<ALumine>(GetOwner());
}


ALuminePlayerController* UElementAttachComponent::GetOwnerLumineController() const
{
	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine)) return nullptr;
	return Cast<ALuminePlayerController>(OwnerLumine->GetController());
}


bool UElementAttachComponent::IsOwnerLocallyControlled() const
{
	ALumine* OwnerLumine = GetOwnerLumine();
	return IsValid(OwnerLumine) && OwnerLumine->IsLocallyControlled();
}

bool UElementAttachComponent::bIsElementImmune()
{
	// 组件可能处于世界销毁/未注册阶段，GetWorld() 可能为 null。
	UWorld* World = GetWorld();
	if (!IsValid(World)) return false;
	return World->GetTimeSeconds() < ElementImmuneEndTime;
}


void UElementAttachComponent::Multicast_ShowElementalBurstWarning_Implementation(const FElementReactionDefinition& ReactionDefinition)
{
	// 组播到所有端，但只有爆发受害者自己（本地控制端）才显示警告。
	if (!IsOwnerLocallyControlled()) return;

	ALuminePlayerController* PC = GetOwnerLumineController();
	if (!IsValid(PC)) return;

	PC->SetElementalBurstWarning(GetElementBurstDisplayName(ReactionDefinition));
}


void UElementAttachComponent::Multicast_PlayElementBurstVFX_Implementation(const FElementReactionDefinition& ReactionDefinition)
{
	// 所有端都在爆发角色身上播放特效：先清掉上一次的，避免连续爆发时多个 Niagara 叠加。
	ClearElementBurstVFX();

	UNiagaraSystem* BurstSystem = ReactionDefinition.VFXToPlay;
	if (!IsValid(BurstSystem)) return;

	ALumine* OwnerLumine = GetOwnerLumine();
	if (!IsValid(OwnerLumine)) return;
	USkeletalMeshComponent* Mesh = OwnerLumine->GetMesh();
	if (!IsValid(Mesh)) return;

	// 附着到角色 mesh，跟随角色移动；bAutoDestroy=false，由计时器统一销毁。
	BurstNiagaraComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
		BurstSystem, Mesh, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator,
		EAttachLocation::SnapToTarget, false);

	// 各端各自计时销毁，不依赖服务器计时器跨端同步。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BurstVFXTimerHandle, this,
			&UElementAttachComponent::ClearElementBurstVFX, ElementBurstVFXDuration, false);
	}
}


void UElementAttachComponent::ClearElementBurstVFX()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BurstVFXTimerHandle);
	}

	if (IsValid(BurstNiagaraComponent))
	{
		BurstNiagaraComponent->DestroyComponent();
	}
	BurstNiagaraComponent = nullptr;
}


FString UElementAttachComponent::GetElementBurstDisplayName(const FElementReactionDefinition& ReactionDefinition) const
{
	return ReactionDefinition.ElementalBurstName;
}


