

#include "Component/CombatComponent.h"

#include "NiagaraFunctionLibrary.h"
#include "Camera/CameraComponent.h"
#include "Character/Lumine.h"
#include "Component/ElementAttachComponent.h"
#include "Component/LagCompensationComponent.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameMode/LumineGameMode.h"
#include "HUD/LumineHUD.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Weapon/Weapon.h"
#include "Weapon/Shotgun.h"
#include "PlayerController/LuminePlayerController.h"
#include "PlayerState/LuminePlayerState.h"
#include "PlayerState/Team.h"
#include "Props/BombPlanter.h"
#include "Weapon/ProjectileWeapon.h"


UCombatComponent::UCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

}


void UCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	
	if (IsValid(Character))
	{
		Character->GetCharacterMovement()->MaxWalkSpeed = GetNormalMaxWalkSpeed();
		
		DefaultFOV = Character->GetFollowCamera()->FieldOfView;
		CurrentFOV = DefaultFOV;
	}
}

float UCombatComponent::GetNormalMaxWalkSpeed() const
{
	return bIsAiming ? AimWalkSpeed : BaseWalkSpeed;
}

void UCombatComponent::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	// ATTENTION: Replication is only one way, from the server to the client.
	DOREPLIFETIME(UCombatComponent, EquippedWeapon);
	DOREPLIFETIME(UCombatComponent, bIsAiming); 
	DOREPLIFETIME(UCombatComponent, CombatState);
}

void UCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	
	if (Character && Character->IsLocallyControlled())
	{

		FHitResult HitResult;
		TraceUnderCrosshairs(HitResult);
		HitTarget = HitResult.ImpactPoint;		
		
		SetHUDCrosshairs(DeltaTime);
		InterpFOV(DeltaTime);

		// 枪口遮挡状态的双向边沿检测：拉出墙补开镜、贴回墙收镜。
		// SetAiming 只在按键瞬间调一次，贴墙/拉出墙时的镜状态变化靠这里同步。
		UpdateSniperScopeForMuzzle();

		if (IsValid(Character->GetFollowCamera()))
		{
			if (IsValid(EquippedWeapon))
			{
				if (!Character->GetWorldTimerManager().IsTimerActive(FireTimerHandle) && EquippedWeapon->bIsAutomaticWeapon)
				{
					// Interp the Recoil offset when stop shooting
					RecoilOffset = FMath::RInterpTo(RecoilOffset, FRotator::ZeroRotator, DeltaTime, EquippedWeapon->RecoilRecoverySpeed);
				}
				else if (!EquippedWeapon->bIsAutomaticWeapon)
				{
					// Interp immediately when using the shotgun and sniper rifle(not the automatic weapon).
					RecoilOffset = FMath::RInterpTo(RecoilOffset, FRotator::ZeroRotator, DeltaTime, EquippedWeapon->RecoilRecoverySpeed);
				}

				// 后坐力恢复时同步回武器，保证 ProjectileWeapon 的弹道方向也跟着回正，
				// 否则 Fire() 里会一直使用上次 AddRecoil 写入的旧偏移。
				EquippedWeapon->RecoilOffset = RecoilOffset;
			}
			else
			{
				RecoilOffset = FRotator::ZeroRotator;
			}

			const FRotator FinalCameraOffset = RecoilOffset + VisualHeadShotOffset;
			Character->GetFollowCamera()->SetRelativeRotation(FinalCameraOffset);

			// Always Recover the headshot offset.
			VisualHeadShotOffset = FMath::RInterpTo(VisualHeadShotOffset, FRotator::ZeroRotator, DeltaTime, 5.f);
		}
	}

}


void UCombatComponent::EquipWeapon(AWeapon* WeaponToEquip)
{
	if (Character == nullptr || WeaponToEquip == nullptr) return;

	// 换枪打断换弹：服务器权威收尾，已装进弹匣的弹药保留（不回退）。
	FinishReload();

	// 换枪时强制收起狙击镜（本地表现）：可能从狙击枪切到别的枪，镜不能残留。
	if (IsValid(Character) && Character->IsLocallyControlled())
	{
		if (ALuminePlayerController* LocalPC = Cast<ALuminePlayerController>(Character->Controller))
		{
			LocalPC->ResetSniperScope();
		}
	}

	if (IsValid(EquippedWeapon))
	{
		// Check if holding a weapon.
		EquippedWeapon->Dropped();
		// Only execute on the SERVER, Client execute on OnRep_EquippedWeapon.
		// 永远不要在只会在Server执行的方法中尝试设置Client自己的HUD！！！！！
		UpdateWeaponHUD(0.f);
	}

	EquippedWeapon = WeaponToEquip;
	EquippedWeapon->SetWeaponState(EWeaponState::EWS_Equipped);
	const USkeletalMeshSocket* HandSocket = Character->GetMesh()->GetSocketByName(FName("hand_r_socket"));
	if (HandSocket)
	{
		HandSocket->AttachActor(EquippedWeapon, Character->GetMesh());
	}
	EquippedWeapon->SetOwner(Character);

	// 抽枪音效：服务器本地播一次（Listen Server 主机能听到）。
	// 不再用 Multicast 携带武器指针——购买链路里武器是刚 spawn 的，组播 RPC 到达客户端时
	// 该武器还没复制过去，引用解析失败导致客户端漏播。客户端改由 OnRep_EquippedWeapon
	// 在本地播放（那时武器引用已复制到位），服务器不跑自己的 OnRep，故不会重复。
	EquippedWeapon->PlayDrawSound();
	UpdateWeaponHUD(1.f);
	EquippedWeapon->SetHUDAmmo();
	EquippedWeapon->SetHUDWpnInfo();
	EquippedWeapon->SetHUDTotalAmmo();
	Character->GetCharacterMovement()->bOrientRotationToMovement = false;
	Character->bUseControllerRotationYaw = true;
}

void UCombatComponent::DropWeapon()
{
	// 炸弹处理期间（安放/拆除）禁止主动丢枪，保证交互过程中手中武器状态不变。
	// DropWeapon 只在服务器执行（Listen Server 本地 + 客户端 Server RPC），此处即权威门禁；
	// 客户端武器是服务器复制的副本，服务器不丢则表现自然不变，无需客户端预判。
	if (CombatState == ECombatState::ECS_BombPlanting || CombatState == ECombatState::ECS_BombDefusing)
	{
		return;
	}

	// 丢枪打断换弹：服务器权威收尾，已装进弹匣的弹药保留。
	FinishReload();

	// 丢枪强制收起狙击镜（本地表现）。
	if (IsValid(Character) && Character->IsLocallyControlled())
	{
		if (ALuminePlayerController* LocalPC = Cast<ALuminePlayerController>(Character->Controller))
		{
			LocalPC->ResetSniperScope();
		}
	}

	if (IsValid(EquippedWeapon))
	{
		EquippedWeapon->Dropped();
		EquippedWeapon = nullptr;
		
		// 当丢弃武器的时候，需要修改布尔值。
		// 防止出现在瞄准期间切枪会导致移速没有办法正常恢复的问题。
		bIsAiming = false;
		if (IsValid(Character))
		{
			UElementAttachComponent* ElementComp = Character->GetElementAttachComponent();
			if (!IsValid(ElementComp) || !ElementComp->GetIsLumineSlowedDown())
			{
				Character->GetCharacterMovement()->MaxWalkSpeed = BaseWalkSpeed;
			}
		}
		Character->GetCharacterMovement()->bOrientRotationToMovement = true;
		Character->bUseControllerRotationYaw = false;
		UpdateWeaponHUD(0.f);
	}
}

void UCombatComponent::Reload()
{
	if (!IsValid(EquippedWeapon) || EquippedWeapon->TotalAmmo <= 0 || 
		EquippedWeapon->MagCapacity == EquippedWeapon->CurrentAmmo || 
		CombatState == ECombatState::ECS_Reloading) return;
	
	Server_Reload();
}

void UCombatComponent::Server_Reload_Implementation()
{
	// 服务器权威再判一次（幂等守卫）：
	// 客户端 Reload() 的前置检查用的是复制来的滞后值，网络延迟下连按 R 会对服务器
	// 重复发 RPC。若不拦截，每次都会 PlayReloadMontage 把蒙太奇重置到开头，导致
	// AnimNotify_FinishReloading / 霰弹的 ReloadShotgunShell Notify 永远到不了，
	// CombatState 永久卡在 Reloading → 之后无法换弹（多人偶发无法换弹的主因）。
	// 该守卫对所有武器一致：霰弹枪逐发装填期间 CombatState 同为 Reloading，
	// 拦截重复请求恰好保护它的逐发节奏不被重置。不改动霰弹枪的弹药结算逻辑。
	if (!IsValid(Character) || !IsValid(EquippedWeapon)) return;
	if (EquippedWeapon->TotalAmmo <= 0) return;
	if (EquippedWeapon->CurrentAmmo >= EquippedWeapon->MagCapacity) return;
	if (CombatState == ECombatState::ECS_Reloading) return;

	// 在这里只是设置视觉效果Montage相关，真正加减子弹的地方在AminNotify里面。
	
	// 在这里将状态改为Reloading。
	CombatState = ECombatState::ECS_Reloading;
	
	HandleReload();
}

void UCombatComponent::ReloadOneShell()
{
	// 弹药是复制属性，只有服务器能改。
	if (!IsValid(Character) || !Character->HasAuthority()) return;
	if (!IsValid(EquippedWeapon)) return;

	// 只处理霰弹枪。
	if (EquippedWeapon->WeaponType != EWeaponType::EWT_Shotgun) return;

	// 被打断后会修改State为Unoccupied，Gate它以禁止继续装弹。
	if (CombatState != ECombatState::ECS_Reloading) return;

	// 前置判断：备弹耗尽或弹匣已满。
	if (EquippedWeapon->TotalAmmo <= 0 || EquippedWeapon->CurrentAmmo >= EquippedWeapon->MagCapacity)
	{
		FinishReload();
		return;
	}

	// 装弹
	EquippedWeapon->AddAmmo(1);
	EquippedWeapon->TotalAmmo -= 1;
	
	ALuminePlayerController* LocalController = Cast<ALuminePlayerController>(Character->Controller);
	if (IsValid(LocalController))
	{
		LocalController->SetHUDWeaponTotalAmmo(EquippedWeapon->TotalAmmo);
	}

	// 后置判断：加了这一个Shell之后备弹耗尽或弹匣已满。
	if (EquippedWeapon->CurrentAmmo >= EquippedWeapon->MagCapacity || EquippedWeapon->TotalAmmo <= 0)
	{
		FinishReload();
	}
}

void UCombatComponent::FinishReload()
{
	if (CombatState != ECombatState::ECS_Reloading) return;
	
	SetCombatState(ECombatState::ECS_Unoccupied);

	// 服务器自己不跑 OnRep。
	if (IsValid(Character))
	{
		Character->StopReloadMontage();
	}
}


int32 UCombatComponent::AmountToReload()
{
	if (!IsValid(EquippedWeapon)) return 0;
	
	int32 RoomInMag = EquippedWeapon->MagCapacity - EquippedWeapon->CurrentAmmo;
	int32 Least = FMath::Min(EquippedWeapon->TotalAmmo, RoomInMag);
	return FMath::Clamp(RoomInMag, 0, Least);
}

void UCombatComponent::PlantBomb(ABombPlanter* BombPlanter)
{
	// Only Execute on the SERVER, also set the timer in the server.
	if (CombatState != ECombatState::ECS_Unoccupied) return;

	ALumineGameMode* LumineGameMode = GetWorld()->GetAuthGameMode<ALumineGameMode>();
	if (!IsValid(LumineGameMode) || !LumineGameMode->TryStartPlanting(BombPlanter)) return;
	
	ActiveBombPlanter = BombPlanter;
	SetCombatState(ECombatState::ECS_BombPlanting);
	GetWorld()->GetTimerManager().SetTimer(BombPlantTimer, this, &UCombatComponent::BombPlantTimerFinished, PlantBombTime);

	// 服务器本地不跑 OnRep，主机 HUD 必须在这里主动同步。
	SyncBombHUD();
}

void UCombatComponent::DefuseBomb(ABombPlanter* BombPlanter)
{
	if (CombatState != ECombatState::ECS_Unoccupied) return;

	ALumineGameMode* LumineGameMode = GetWorld()->GetAuthGameMode<ALumineGameMode>();
	if (!IsValid(LumineGameMode) || !LumineGameMode->TryStartDefusing(BombPlanter)) return;
	
	ActiveBombPlanter = BombPlanter;
	SetCombatState(ECombatState::ECS_BombDefusing);
	GetWorld()->GetTimerManager().SetTimer(DefuseBombTimer, this, &UCombatComponent::DefuseBombTimerFinished, DefuseBombTime);

	// 服务器本地不跑 OnRep，主机 HUD 必须在这里主动同步。
	SyncBombHUD();
}

void UCombatComponent::BombPlantTimerFinished()
{
	// 计时完成：先把状态复位 + 清 HUD（服务器本地），再把权威结果交给 GameMode。
	SetCombatState(ECombatState::ECS_Unoccupied);
	SyncBombHUD();
	
	// 播放炸弹安放后警告的音效
	ActiveBombPlanter.Get()->Multicast_PlayPlantedWarningFX();

	ALumineGameMode* LumineGameMode = GetWorld()->GetAuthGameMode<ALumineGameMode>();
	if (IsValid(LumineGameMode))
	{
		LumineGameMode->NotifyPlantFinished(ActiveBombPlanter.Get());
	}
	ActiveBombPlanter.Reset();
}

void UCombatComponent::DefuseBombTimerFinished()
{
	// 计时完成：先把状态复位 + 清 HUD（服务器本地），再把权威结果交给 GameMode。
	SetCombatState(ECombatState::ECS_Unoccupied);
	SyncBombHUD();

	ActiveBombPlanter.Get()->Multicast_StopPlantedWarningFX();
	
	ALumineGameMode* LumineGameMode = GetWorld()->GetAuthGameMode<ALumineGameMode>();
	if (IsValid(LumineGameMode) && IsValid(Character))
	{
		LumineGameMode->NotifyDefuseFinished(ActiveBombPlanter.Get(), Character);
	}
	ActiveBombPlanter.Reset();
}

void UCombatComponent::InterruptBombAction()
{
	// 服务器本地的打断收尾：清所有可能的炸弹 Timer + 复位状态 + 清本地 HUD。
	GetWorld()->GetTimerManager().ClearTimer(BombPlantTimer);
	GetWorld()->GetTimerManager().ClearTimer(DefuseBombTimer);
	
	ALumineGameMode* LumineGameMode = GetWorld()->GetAuthGameMode<ALumineGameMode>();
	if (IsValid(LumineGameMode))
	{
		if (CombatState == ECombatState::ECS_BombPlanting)
		{
			LumineGameMode->AbortPlanting(ActiveBombPlanter.Get());
			Character->Multicast_InterruptPlantingBroadcast();
		}
		else if (CombatState == ECombatState::ECS_BombDefusing)
		{
			LumineGameMode->AbortDefusing(ActiveBombPlanter.Get());
			Character->Multicast_InterruptDefusingBroadcast();
		}
	}
	ActiveBombPlanter.Reset();
	SetCombatState(ECombatState::ECS_Unoccupied);
	SyncBombHUD();
}

void UCombatComponent::SpawnWeapon(EWeaponType WeaponType)
{
	// Only Run on the SERVER.
	
	UWorld* World = GetWorld();
	if (!IsValid(World)) return;
	
	// 用 Find 而非 operator[]：未配置的武器类型不能在 Map 里插入空类，
	// 否则 SpawnActor 拿到空类会报错、EquipWeapon(nullptr) 静默失败。
	TSubclassOf<AWeapon>* FoundClass = SpawnWeaponMap.Find(WeaponType);
	if (!FoundClass || !(*FoundClass)) return;

	AWeapon* SpawnedWeapon = World->SpawnActor<AWeapon>(*FoundClass,
		Character->GetActorLocation(), Character->GetActorRotation());
	EquipWeapon(SpawnedWeapon);
}

void UCombatComponent::Server_InterruptBombAction_Implementation()
{
	// 只处理正在进行的炸弹操作，避免无关输入也触发状态写入/复制。
	if (CombatState != ECombatState::ECS_BombPlanting && CombatState != ECombatState::ECS_BombDefusing) return;

	InterruptBombAction();
}

void UCombatComponent::HandleReload()
{
	Character->PlayReloadMontage();
}

void UCombatComponent::SetAiming(bool bSetAiming)
{
	bIsAiming = bSetAiming;
	
	if (!IsValid(EquippedWeapon)) return;
	// 特例：当使用狙击枪的时候，不允许换弹的时候开镜。
	if (EquippedWeapon->WeaponType == EWeaponType::EWT_SniperRifle && CombatState == ECombatState::ECS_Reloading) return;
	
	// Using the server RPC
	// If Server,it will run on the server;
	// If Client,it will run on the server as well.
	// So No need to check authority.
	Server_SetAiming(bSetAiming);
	if (IsValid(Character))
	{
		// 元素减速期间锁定速度：瞄准切换不覆盖减速值，减速结束由元素组件还原。
		UElementAttachComponent* ElementComp = Character->GetElementAttachComponent();
		if (!IsValid(ElementComp) || !ElementComp->GetIsLumineSlowedDown())
		{
			Character->GetCharacterMovement()->MaxWalkSpeed = GetNormalMaxWalkSpeed();
		}
	}
	
	if (IsValid(Character) && Character->IsLocallyControlled() &&
		IsValid(EquippedWeapon) && EquippedWeapon->WeaponType == EWeaponType::EWT_SniperRifle &&
		// 开镜需要枪口通畅；松镜不受遮挡限制，否则贴墙松手会让镜卡住不关。
		(!bSetAiming || !IsMuzzleBlocked()))
	{
		if (ALuminePlayerController* LocalPC = Cast<ALuminePlayerController>(Character->Controller))
		{
			LocalPC->SetSniperScope(bSetAiming);
		}
	}
}

void UCombatComponent::UpdateSniperScopeForMuzzle()
{
	// 只在本地控制、狙击枪时检测；其余情况仅同步上一帧状态。
	if (!IsValid(Character) || !Character->IsLocallyControlled() ||
		!IsValid(EquippedWeapon) || EquippedWeapon->WeaponType != EWeaponType::EWT_SniperRifle)
	{
		bWasMuzzleBlocked = false;
		return;
	}

	const bool bMuzzleBlockedNow = IsMuzzleBlocked();

	if (ALuminePlayerController* LocalPC = Cast<ALuminePlayerController>(Character->Controller))
	{
		// blocked → clear 的边沿，且仍在瞄准、不在换弹：补触发开镜。
		// 与 SetAiming 语义对齐（狙击枪换弹中不允许开镜）；只在边沿触发，
		// Widget 内部对 ZoomingIn/Hold 幂等，不会重启动画。
		if (bWasMuzzleBlocked && !bMuzzleBlockedNow && bIsAiming &&
			CombatState != ECombatState::ECS_Reloading)
		{
			LocalPC->SetSniperScope(true);
		}
		// clear → blocked 的边沿：贴回墙，倒放收镜，与松手行为一致。
		// 不检查 bIsAiming：只要枪口被挡就不该显示镜。
		else if (!bWasMuzzleBlocked && bMuzzleBlockedNow)
		{
			LocalPC->SetSniperScope(false);
		}
	}

	bWasMuzzleBlocked = bMuzzleBlockedNow;
}

void UCombatComponent::Fire()
{
	if (!CanFire())
	{
		if (!Character->GetWorldTimerManager().IsTimerActive(FireTimerHandle))
		{
			// Avoid Spamming the empty fire sound.
			EquippedWeapon->PlayEmptyFireSound();
		}
		return;
	}
	
	bCanFire = false;
	Server_Fire(HitTarget);
	AddRecoil();
	LocalFire(HitTarget);
    if (IsValid(EquippedWeapon))
    {
        CrosshairShootFactor = FMath::Clamp(CrosshairShootFactor + 0.3f, 0.f, 2.f);
    }
    StartFireTimer();

}

void UCombatComponent::FireButtonPressed(bool bPressed)
{
	
	if (IsMuzzleBlocked()) return;
	
	bFireButtonPressed =  bPressed;
	if (bFireButtonPressed)
	{
		Fire();
	}
}

void UCombatComponent::StartFireTimer()
{
	if (!IsValid(EquippedWeapon) || !IsValid(Character)) return;
	
	Character->GetWorldTimerManager().SetTimer(FireTimerHandle, this, &UCombatComponent::FireTimerFinished, EquippedWeapon->FireDelay);
}

void UCombatComponent::FireTimerFinished()
{
	if (!IsValid(Character)) return;

	// 冷却到期就必须恢复开火能力：绝不能因为这段时间武器被丢弃/替换（EquippedWeapon 为空）而提前返回。
	Character->GetWorldTimerManager().ClearTimer(FireTimerHandle);
	bCanFire = true;
	
	if (bFireButtonPressed && IsValid(EquippedWeapon) && EquippedWeapon->bIsAutomaticWeapon)
	{
		Fire();
	}
}

void UCombatComponent::TraceUnderCrosshairs(FHitResult& TraceHitResult)
{
	if (!IsValid(GEngine) || !IsValid(GEngine->GameViewport)) return;
	
	FVector2D ViewportSize;
	GEngine->GameViewport->GetViewportSize(ViewportSize);
	
	// Get the center of the viewport, and change it to world location(center of the camera)
	FVector2D CrosshairLocation(ViewportSize.X/2.f, ViewportSize.Y/2.f);
	FVector CrosshairWorldPosition;
	FVector CrosshairWorldDirection;
	bool bScreenToWorld = UGameplayStatics::DeprojectScreenToWorld(
		UGameplayStatics::GetPlayerController(this, 0), 
		CrosshairLocation, 
		CrosshairWorldPosition, 
		CrosshairWorldDirection
		); 
	
	if (bScreenToWorld)
	{
		FVector Start = CrosshairWorldPosition;
		float DistanceToCharacter = (Character->GetActorLocation() - Start).Size();
		Start += CrosshairWorldDirection * (DistanceToCharacter + 50.f);
		FVector End = Start + CrosshairWorldDirection * TRACE_LENGTH;
		FCollisionQueryParams CollisionQueryParams;
		CollisionQueryParams.AddIgnoredActor(Character);
		GetWorld()->LineTraceSingleByChannel(TraceHitResult, Start, End, ECC_Visibility, CollisionQueryParams);
		
		if (!TraceHitResult.bBlockingHit)
		{
			// Not hit anything
			TraceHitResult.ImpactPoint = End;
		}
		
		AActor* HitActor = TraceHitResult.GetActor();
		if (IsValid(HitActor) && HitActor->Implements<UInteractCrosshairInterface>())
		{
			// 命中实现了交互准星接口的角色（目前只有 ALumine）：
			// 敌人 -> 红色，队友 -> 绿色；任一方无队伍时回退白色避免误判。
			ALumine* HitCharacter = Cast<ALumine>(HitActor);
			ALuminePlayerState* HitPlayerState = IsValid(HitCharacter) ? HitCharacter->GetPlayerState<ALuminePlayerState>() : nullptr;
			ALuminePlayerState* MyPlayerState = IsValid(Character) ? Character->GetPlayerState<ALuminePlayerState>() : nullptr;

			if (IsValid(HitPlayerState) && IsValid(MyPlayerState)
				&& HitPlayerState->Team != ETeam::ET_NoTeam && MyPlayerState->Team != ETeam::ET_NoTeam)
			{
				HUDPackage.RGB = (HitPlayerState->Team == MyPlayerState->Team)
					? FVector(0.f, 1.f, 0.f)   // 队友：绿色
					: FVector(1.f, 0.f, 0.f);  // 敌人：红色
			}
			else
			{
				HUDPackage.RGB = FVector(1.f, 1.f, 1.f);
			}
		}
		else
		{
			// 未命中角色（墙体/场景）：白色。
			HUDPackage.RGB = FVector(1.f, 1.f, 1.f);
		}
	}
	
}

void UCombatComponent::SetHUDCrosshairs(float DeltaTime)
{
	// Get the HUD via LuminePlayerController.
	if (!IsValid(Character)|| !IsValid(Character->GetController())) return;
	
	if (!IsValid(Controller))
	{
		Controller = Cast<ALuminePlayerController>(Character->GetController());
	}
	
	if (IsValid(Controller))
	{
		HUD = HUD == nullptr ? Cast<ALumineHUD>(Controller->GetHUD()) : HUD;
		if (IsValid(HUD) && IsValid(EquippedWeapon))
		{
			if (IsMuzzleBlocked() && bIsAiming)
			{
				HUDPackage.CrosshairCenter = EquippedWeapon->CrosshairNotValid;
				HUDPackage.CrosshairLeft = nullptr;
				HUDPackage.CrosshairRight = nullptr;
				HUDPackage.CrosshairTop = nullptr;
				HUDPackage.CrosshairBottom = nullptr;			
			}
			else
			{
				HUDPackage.CrosshairCenter = EquippedWeapon->CrosshairsCenter;
				HUDPackage.CrosshairLeft = EquippedWeapon->CrosshairsLeft;
				HUDPackage.CrosshairRight = EquippedWeapon->CrosshairsRight;
				HUDPackage.CrosshairTop = EquippedWeapon->CrosshairsTop;
				HUDPackage.CrosshairBottom = EquippedWeapon->CrosshairsBottom;						
			}
		}
		
		// Calculate crosshair spread.
		FVector2D WalkSpeedRange(0.f, BaseWalkSpeed); 
		FVector2D VelocityMappedRange(0.f, 1.f);
		FVector Velocity = Character->GetVelocity();
		CrosshairVelocityFactor = FMath::GetMappedRangeValueClamped(WalkSpeedRange, VelocityMappedRange, Velocity.Size2D());
		
		if (Character->GetCharacterMovement()->IsFalling())
		{
			CrosshairInAirFactor = FMath::FInterpTo(CrosshairInAirFactor, 2.25f, DeltaTime, 2.f);
		}
		else
		{
			CrosshairInAirFactor = FMath::FInterpTo(CrosshairInAirFactor, 0.f, DeltaTime, 8.f);
		}
		
		if (bIsAiming)
		{
			CrosshairAimFactor = FMath::FInterpTo(CrosshairAimFactor, 0.3f, DeltaTime, 12.f);
			HUDPackage.CrosshairOpacity = 1.f;
		}
		else
		{
			CrosshairAimFactor = FMath::FInterpTo(CrosshairAimFactor, 0.f, DeltaTime, 12.f);
			HUDPackage.CrosshairOpacity = 0.5f;
		}
		
		if (!Character->GetWorldTimerManager().IsTimerActive(FireTimerHandle))
		{
			CrosshairShootFactor = FMath::FInterpTo(CrosshairShootFactor, 0.f, DeltaTime, 5.f);
		}
		
		HUDPackage.CrosshairSpread = 0.5f + CrosshairVelocityFactor + CrosshairInAirFactor - CrosshairAimFactor + CrosshairShootFactor;
		
		// SPECIAL FOR PROJECTILE WEAPON : GIVE THE FACTOR
		if (IsValid(EquippedWeapon))
		{
			AProjectileWeapon* ProjWpn = Cast<AProjectileWeapon>(EquippedWeapon);
			if (ProjWpn)
			{
				FVector2D CrosshairSpreadRange(0.2f, 3.5f);
				FVector2D ScatterRange(ProjWpn->MinScatterAngle, ProjWpn->MaxScatterAngle);
				ScaAng = FMath::GetMappedRangeValueClamped(CrosshairSpreadRange, ScatterRange, HUDPackage.CrosshairSpread);
				// UE_LOG(LogTemp, Warning, TEXT(" ORI ScatterAngle : %f"), ScaAng)
				ProjWpn->ScatterAngle =  HUDPackage.CrosshairSpread;
			}
		}
		
		HUD->SetHUDPackage(HUDPackage);
	}
}

void UCombatComponent::InterpFOV(float DeltaTime)
{
	const bool bHasWeapon = IsValid(EquippedWeapon);

	// 狙击枪换弹特例：换弹期间保持 FOV 不变。
	if (bHasWeapon && EquippedWeapon->WeaponType == EWeaponType::EWT_SniperRifle && CombatState == ECombatState::ECS_Reloading) return;
	
	const bool bSniperMuzzleBlocked = bHasWeapon && EquippedWeapon->WeaponType == EWeaponType::EWT_SniperRifle && IsMuzzleBlocked();

	if (bHasWeapon && bIsAiming && !bSniperMuzzleBlocked)
	{
		CurrentFOV = FMath::FInterpTo(CurrentFOV, EquippedWeapon->GetZoomedFOV(), DeltaTime, EquippedWeapon->GetZoomedInterpSpeed());
	}
	else
	{
		CurrentFOV = FMath::FInterpTo(CurrentFOV, DefaultFOV, DeltaTime, ZoomedInterpSpeed);
	}
	
	if (IsValid(Character) && Character->GetFollowCamera())
	{
		Character->GetFollowCamera()->SetFieldOfView(CurrentFOV);
	}
	
}

bool UCombatComponent::IsMuzzleBlocked()
{
	if (!IsValid(Character) || !IsValid(Character->GetMesh())) return false;
	if (!IsValid(EquippedWeapon)) return false;
	
	FVector Start = Character->GetActorLocation();
	Start.Z += 20.f;
	FVector ForwardDirection = Character->GetActorForwardVector(); 
	FVector End = Start + ForwardDirection *  EquippedWeapon->GetUnableToAimLength();
	
	FHitResult MuzzleHit;
	FCollisionQueryParams CollisionQueryParams;
	CollisionQueryParams.AddIgnoredActor(Character);
	CollisionQueryParams.AddIgnoredActor(EquippedWeapon);

	if (GetWorld())
	{
		// DrawDebugLine(GetWorld(), Start, End, FColor::Red, false, 2.f, 0, 2.f);
		return GetWorld()->LineTraceSingleByChannel(MuzzleHit, Start, End, ECC_Visibility, CollisionQueryParams);
	}
	return false;
	
}

void UCombatComponent::AddRecoil()
{
	if (!IsValid(EquippedWeapon)) return;

	FRotator RecoilPerShot = EquippedWeapon->RecoilPerShot;
	FRotator MaxRecoil = EquippedWeapon->MaxRecoil;

	// 蹲伏有减少后坐力的加成
	float Scale = Character->bIsCrouched ? 0.5f : 1.f;

	// Pitch单向向上；Yaw正负随机向左右飘
	RecoilOffset.Pitch += RecoilPerShot.Pitch * Scale;
	RecoilOffset.Yaw += FMath::RandRange(-RecoilPerShot.Yaw, RecoilPerShot.Yaw) * Scale;
	
	// 钳制最大的后坐力范围
	RecoilOffset.Pitch = FMath::Clamp(RecoilOffset.Pitch, 0.f, MaxRecoil.Pitch);
	RecoilOffset.Yaw = FMath::Clamp(RecoilOffset.Yaw, -MaxRecoil.Yaw, MaxRecoil.Yaw);
	
	// 将RecoilOffset的数据写到Weapon里面
	EquippedWeapon->RecoilOffset = RecoilOffset;
}

bool UCombatComponent::CanFire()
{
	if (!IsValid(EquippedWeapon)) return false;

	// 允许 Reloading 时发起开火请求：换弹中按开火 = 打断换弹并开火。
	bool bStateAllowsFire = (CombatState == ECombatState::ECS_Unoccupied || CombatState == ECombatState::ECS_Reloading);

	return (EquippedWeapon->CurrentAmmo > 0.f && bCanFire && !IsMuzzleBlocked() && bStateAllowsFire);
}

void UCombatComponent::Server_Fire_Implementation(const FVector_NetQuantize& TraceHitTarget)
{
	// 开火打断换弹：服务器权威收尾（清 CombatState + 本地停蒙太奇），
	// 状态复制回客户端后由 OnRep_CombatState 停掉各客户端的换弹蒙太奇。
	FinishReload();

	// 霰弹枪：弹道表现由服务器统一裁决（随机散射 + Trace），命中结果随专用组播下发。
	// 伤害归属分两种：
	//   - ListenServer 主机本机开火（IsLocallyControlled，无网络延迟）：服务器就地结算，无需 rewind；
	//   - 远程客户端开火：开火端在 LocalFire 里本地预测弹道，把每颗命中信息经
	//     Server_ShotgunScoreRequest 上报，服务器用 GetServerTime - SingleTripTime
	//     回退各目标 HitBox 后验证计分（LagComp）。此处只产出权威弹道表现，避免双扣。
	//   - 高 Ping 关闭 LagComp（bUseServerSideRewind=false）：计分 RPC 会被门禁拒绝，
	//     这里必须就地结算兜底，否则远程客户端打出零伤害。标志在服务器为权威值。
	if (IsValid(EquippedWeapon) && EquippedWeapon->WeaponType == EWeaponType::EWT_Shotgun)
	{
		if (AShotgun* Shotgun = Cast<AShotgun>(EquippedWeapon))
		{
			FVector Velocity = IsValid(Character) ? Character->GetVelocity() : FVector::ZeroVector;
			Velocity.Z = 0.f;
			AController* InstigatorController = IsValid(Character) ? Character->GetController() : nullptr;
			const bool bApplyDamage = IsValid(Character) &&
				(Character->IsLocallyControlled() || !Shotgun->bUseServerSideRewind);

			const TArray<FShotgunPelletHit> PelletHits = Shotgun->ServerTracePellets(TraceHitTarget, Velocity, InstigatorController, bApplyDamage);
			Multicast_ShotgunFire(PelletHits);
			return;
		}
	}

	Multicast_Fire(TraceHitTarget);
}

void UCombatComponent::Multicast_Fire_Implementation(const FVector_NetQuantize& TraceHitTarget)
{
	if (!IsValid(Character)) return;
	
	if (Character->IsLocallyControlled()) return;

	// LINK : 客户端向服务端申请调用，服务端收到申请，调用组播函数，让服务端和客户端同时运行
	LocalFire(TraceHitTarget);
}


void UCombatComponent::LocalFire(const FVector_NetQuantize& TraceHitTarget)
{
	// 组播开火 RPC 可能在"丢枪/换枪/阵亡"之后才到达：EquippedWeapon 是 ReplicatedUsing 属性，
	// 复制常滞后于 RPC，且 DropWeapon 会把它置 nullptr。旧代码只判 Character，
	// 第 802 行 EquippedWeapon->Fire() 读 0x0 崩溃（打包版带符号日志已实证，人多时高发）。
	if (!IsValid(Character) || !IsValid(EquippedWeapon)) return;

	{
		Character->PlayFireMontage();
		FVector Velocity = Character->GetVelocity();
		Velocity.Z = 0.f;
		EquippedWeapon->Fire(TraceHitTarget, Velocity);
		//UE_LOG(LogTemp, Warning, TEXT("Fire"))

		// 霰弹枪：本地即时预测弹道表现，不等服务器 RTT。
		if (IsValid(EquippedWeapon) && EquippedWeapon->WeaponType == EWeaponType::EWT_Shotgun)
		{
			if (AShotgun* Shotgun = Cast<AShotgun>(EquippedWeapon))
			{
				const TArray<FShotgunPelletHit> Pellets = Shotgun->PlayPredictedPelletEffects(TraceHitTarget, Velocity);

				// 远程客户端把预测命中上报服务器做 LagComp rewind 计分。
				// ListenServer 主机已在 Server_Fire 里就地结算（无延迟），跳过上报避免双扣。
				if (!Character->HasAuthority())
				{
					TArray<FShotgunPelletHitInfo> HitInfos;
					const FVector TraceStart = Shotgun->GetMuzzleFlash()->GetComponentTransform().GetLocation();
					for (const FShotgunPelletHit& Pellet : Pellets)
					{
						if (Pellet.bHitFlesh && IsValid(Pellet.HitCharacter))
						{
							FShotgunPelletHitInfo Info;
							Info.HitCharacter = Pellet.HitCharacter;
							Info.TraceStart = TraceStart;
							Info.HitLocation = Pellet.ImpactPoint;
							HitInfos.Add(Info);
						}
					}

					if (HitInfos.Num() > 0)
					{
						ULagCompensationComponent* LagComp = Character->GetLagCompensationComponent();
						ALuminePlayerController* PC = Cast<ALuminePlayerController>(Character->GetController());
						if (IsValid(LagComp) && IsValid(PC))
						{
							// 客户端看到的目标是过去的状态，回退量需扣掉单程延迟。
							const float HitTime = PC->GetServerTime() - PC->SingleTripTime;
							LagComp->Server_ShotgunScoreRequest(HitInfos, HitTime, Shotgun);
						}
					}
				}
			}
		}
	}
}


void UCombatComponent::Multicast_ShotgunFire_Implementation(const TArray<FShotgunPelletHit>& PelletHits)
{
	if (!IsValid(Character)) return;

	// 去重只针对"本地预测端"：开火客户端已在 LocalFire 播过预测弹道，
	// ListenServer 主机也已通过本地 LocalFire 扣弹，两者都必须退出以免重复扣弹 / 弹道重影。
	// 注意不能用 HasAuthority() 判断：专用服务器上远程玩家的代理同样 HasAuthority，
	// 但它并没有做过本地预测，服务器必须留下来通过 Fire() 扣弹。
	if (Character->IsLocallyControlled()) return;

	// 其他端：按服务器权威命中结果播放表现与基类 Fire（枪口/声音/扣弹/弹壳）。
	Character->PlayFireMontage();
	FVector Velocity = Character->GetVelocity();
	Velocity.Z = 0.f;

	if (IsValid(EquippedWeapon))
	{
		EquippedWeapon->Fire(FVector::ZeroVector, Velocity);

		// 弹道表现严格使用服务器下发的命中结果，不再本地 Trace / 随机。
		if (AShotgun* Shotgun = Cast<AShotgun>(EquippedWeapon))
		{
			Shotgun->PlayPelletEffects(PelletHits);
		}
	}
}


void UCombatComponent::Server_SetAiming_Implementation(bool bSetAiming)
{
	bIsAiming = bSetAiming;
	if (IsValid(Character))
	{
		// 服务器同样尊重元素减速锁定，避免 RPC 把减速速度覆盖回去。
		UElementAttachComponent* ElementComp = Character->GetElementAttachComponent();
		if (!IsValid(ElementComp) || !ElementComp->GetIsLumineSlowedDown())
		{
			Character->GetCharacterMovement()->MaxWalkSpeed = GetNormalMaxWalkSpeed();
		}
	}
}

void UCombatComponent::Multicast_PlayWeaponDrawSound_Implementation(AWeapon* WeaponToPlaySound)
{
	// 已不再调用：购买链路里武器刚 spawn，组播 RPC 到达客户端时该武器还没复制过来，
	// 引用解析失败导致客户端漏播抽枪音效。现改由 EquipWeapon 服务器本地播放 +
	// OnRep_EquippedWeapon 客户端播放（武器引用届时已有效）。保留此 RPC 仅为兼容旧调用。
	if (!IsValid(WeaponToPlaySound)) return;

	WeaponToPlaySound->PlayDrawSound();
}

void UCombatComponent::OnRep_EquippedWeapon()
{
	// 客户端换枪 / 掉枪：服务器那边的 Reset 是本地表现，复制不过来，
	// 所以每个客户端在本地控制时自己收起狙击镜。
	if (IsValid(Character) && Character->IsLocallyControlled())
	{
		if (ALuminePlayerController* LocalPC = Cast<ALuminePlayerController>(Character->Controller))
		{
			LocalPC->ResetSniperScope();
		}
	}

	// 分支一：复制过来的是 null（服务器在死亡掉枪时把 EquippedWeapon 清空了）。
	// 本地拥有者把自己的武器 HUD 隐藏；其他客户端没有 HUD 职责，直接返回。
	if (!IsValid(EquippedWeapon))
	{
		if (IsValid(Character) && Character->IsLocallyControlled())
		{
			Character->GetCharacterMovement()->bOrientRotationToMovement = true;
			Character->bUseControllerRotationYaw = false;
			UpdateWeaponHUD(0.f);

			// 丢枪/死亡收到 null 时，bIsAiming 的复制未必先于本回调到达，
			// 所以不读 GetNormalMaxWalkSpeed()（可能读到旧的 true），直接恢复基础移速。
			UElementAttachComponent* ElementComp = Character->GetElementAttachComponent();
			if (!IsValid(ElementComp) || !ElementComp->GetIsLumineSlowedDown())
			{
				Character->GetCharacterMovement()->MaxWalkSpeed = BaseWalkSpeed;
			}
		}
		return;
	}

	if (!IsValid(Character)) return;

	// Make sure the client can get detached weapon immediately.
	EquippedWeapon->SetWeaponState(EWeaponState::EWS_Equipped);
	const USkeletalMeshSocket* HandSocket = Character->GetMesh()->GetSocketByName(FName("hand_r_socket"));
	if (HandSocket)
	{
		HandSocket->AttachActor(EquippedWeapon, Character->GetMesh());
	}

	// 抽枪音效放到 OnRep 里播：武器已随 EquippedWeapon 复制到客户端，引用必然有效。
	// 购买链路（服务器刚 spawn 的武器）也能可靠出声，修复客户端首次抽枪无声；
	// 服务器不跑自己的 OnRep，EquipWeapon 里已本地播过，不会重复。
	EquippedWeapon->PlayDrawSound();

	Character->GetCharacterMovement()->bOrientRotationToMovement = false;
	Character->bUseControllerRotationYaw = true;

	// 分支二：武器正常复制过来。服务器上跑的 HUD 更新（EquipWeapon 里）到不了客户端，
	// 所以拥有者客户端在这里补一遍：透明度 + 弹药 + 武器名。
	// IsLocallyControlled() 保证只有"武器主人"的机器更新 HUD，其他客户端跳过。
	if (Character->IsLocallyControlled())
	{
		UpdateWeaponHUD(1.f);
		EquippedWeapon->SetHUDAmmo();
		EquippedWeapon->SetHUDWpnInfo();
		EquippedWeapon->SetHUDTotalAmmo();
	}
}

void UCombatComponent::OnRep_CombatState()
{
	switch (CombatState)
	{
	case ECombatState::ECS_Reloading:
		HandleReload();
		break;
		
	case ECombatState::ECS_Unoccupied:
		// 换弹收尾（装满 / 备弹耗尽 / 被打断）：客户端跟着停掉换弹蒙太奇。
		// 服务器不跑自己的 OnRep，已在 FinishReload 里本地停过。
		if (IsValid(Character))
		{
			Character->StopReloadMontage();
		}
		break;
	default:
		break;
	}

	// 炸弹 HUD 统一走 SyncBombHUD：IsLocallyControlled 保证只显示给操作者自己，
	// 其余客户端的这台角色副本不会弹进度条。
	SyncBombHUD();
}

void UCombatComponent::SyncBombHUD()
{
	// 只给本地控制者显示/隐藏，避免其他客户端看到别人的操作进度。
	if (!IsValid(Character) || !Character->IsLocallyControlled()) return;

	// Controller 平时在 SetHUDCrosshairs 里懒加载；首次操作时可能还没 Tick 到，这里兜底取一次。
	if (!IsValid(Controller))
	{
		Controller = Cast<ALuminePlayerController>(Character->GetController());
	}
	if (!IsValid(Controller)) return;

	switch (CombatState)
	{
	case ECombatState::ECS_BombPlanting:
		Controller->SetHUDBombDealing(FString(TEXT("正在破解服务器......")), PlantBombTime);
		break;
	case ECombatState::ECS_BombDefusing:
		Controller->SetHUDBombDealing(FString(TEXT("正在终止破解程序......")), DefuseBombTime);
		break;
	default:
		// Unoccupied / Reloading 都清掉炸弹 HUD（含计时完成与被打断）。
		Controller->ClearHUDBombDealing();
		break;
	}
}

void UCombatComponent::SetCombatState(ECombatState NewState)
{
	// 直接赋值即可：复制 + OnRep_CombatState 会自动把状态变化同步给客户端
	CombatState = NewState;
}

void UCombatComponent::UpdateWeaponHUD(float Opacity)
{
	if (!IsValid(Character)) return;
	
	if (ALuminePlayerController* LocalPC = Cast<ALuminePlayerController>(Character->Controller))
	{
		LocalPC->SetHUDWpnOpacity(Opacity);
	}
}


