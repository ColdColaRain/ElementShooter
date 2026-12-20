
#include "Weapon/HitScanWeapon.h"

#include "NiagaraFunctionLibrary.h"
#include "Character/Lumine.h"
#include "Component/LagCompensationComponent.h"
#include "Kismet/GameplayStatics.h"
#include "PlayerController/LuminePlayerController.h"


AHitScanWeapon::AHitScanWeapon()
{
	PrimaryActorTick.bCanEverTick = true;
	
	bUseServerSideRewind = true;
}

void AHitScanWeapon::BeginPlay()
{
	Super::BeginPlay();
	
}

void AHitScanWeapon::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void AHitScanWeapon::Fire(const FVector& HitTarget, FVector CharacterSpeed)
{
	Super::Fire(HitTarget, CharacterSpeed);
	
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!IsValid(OwnerPawn)) return;
	
	AController* InstigatorController = OwnerPawn->GetController();
	
	FTransform MuzzleTransform = GetMuzzleFlash()->GetComponentTransform();
	FVector Start = MuzzleTransform.GetLocation();
	FVector Direction = (HitTarget - Start).GetSafeNormal();
	FVector End = Start + (HitTarget - Start) * 1.25f;
	
	FHitResult FireHit; 
	UWorld* World = GetWorld();
	if (!IsValid(World)) return;
	
	World->LineTraceSingleByChannel(FireHit, Start, End, ECollisionChannel::ECC_Visibility);
	
	FVector RibbonEnd = End;
	if (FireHit.bBlockingHit)
	{
		RibbonEnd = FireHit.ImpactPoint;
		ALumine* LumineCharacter = Cast<ALumine>(FireHit.GetActor());
		if (IsValid(LumineCharacter) && IsValid(InstigatorController))
		{
			if (HasAuthority())
			{
				// 服务器本机开火（ListenServer 主机）：无 rewind，用命中点对头部 HitBox 做几何判定。
				const bool bHeadShot = LumineCharacter->IsPointInHeadShotBox(FireHit.ImpactPoint);
				const float FinalDamage = bHeadShot ? Damage * GetHeadshotMultiplier() : Damage;
				
				if (bHeadShot) Multicast_PlayHeadShotSFX(FireHit.ImpactPoint, LumineCharacter);
				
				UGameplayStatics::ApplyPointDamage(LumineCharacter, FinalDamage, Direction, FireHit, InstigatorController, this, DamageTypeClass);
			}
			else
			{
				// not on the server, use the server side rewind.
				LumineOwnerCharacter = IsValid(LumineOwnerCharacter)? Cast<ALumine>(OwnerPawn) : LumineOwnerCharacter;
				LumineOwnerController = IsValid(LumineOwnerController)? Cast<ALuminePlayerController>(InstigatorController) : LumineOwnerController;
				if (IsValid(LumineOwnerCharacter) && IsValid(LumineOwnerController) && IsValid(LumineCharacter->GetLagCompensationComponent()))
				{
					// Client仅仅只是获取当前的ServerTime还不够，Server将人物复制给Client也需要时间，所以要再SingleTripTime减去才是正确应该回放的时间。
					float HitTime = LumineOwnerController->GetServerTime() - LumineOwnerController->SingleTripTime;
					LumineCharacter->GetLagCompensationComponent()->Server_ScoreRequest(LumineCharacter, Start, FireHit.ImpactPoint, HitTime, this);
				}
			}
		}
		
		UPhysicalMaterial* HitPhysMat = IsValid(LumineCharacter) ? PM_Flesh : FireHit.PhysMaterial.Get();

		// 命中特效去重（与 Projectile 的 ShouldSuppressVisuals 对称）：
		// - 开火端本地预测已 Trace 到命中点，先在本机即时播一次，不等 RTT；
		// - 服务器权威端走 Multicast 同步给其他端，Multicast 实现会跳过本地开火端，避免双播。
		const bool bFiringClientLocal = IsValid(OwnerPawn) && OwnerPawn->IsLocallyControlled();
		if (HasAuthority())
		{
			// ListenServer 主机本机开火：本机先播，其他端由 Multicast 播放（本机在 Multicast 里被跳过）。
			if (bFiringClientLocal)
			{
				PlayHitEffectsAt(FireHit.ImpactPoint, FRotator::ZeroRotator, HitPhysMat);
			}
			Multicast_OnHitEffects(FireHit.ImpactPoint, FRotator::ZeroRotator, HitPhysMat);
		}
		else if (bFiringClientLocal)
		{
			// 纯客户端本机开火：只播本地预测，不能从 Client 发 Multicast 广播。
			PlayHitEffectsAt(FireHit.ImpactPoint, FRotator::ZeroRotator, HitPhysMat);
		}
	}
	UParticleSystemComponent* Ribbon = UGameplayStatics::SpawnEmitterAtLocation(GetWorld(), RibbonTrail, MuzzleTransform);
	if (IsValid(Ribbon))
	{
		Ribbon->SetVectorParameter(FName("Target"), RibbonEnd);
	}
	
}

bool AHitScanWeapon::ShouldSuppressMulticastHitEffects() const
{
	// 开火端已经通过 PlayHitEffectsAt 本地预测播过了；服务器权威 Multicast 回到该端时跳过，避免双播。
	// 注意不能用 HasAuthority()：ListenServer 主机同时也是本地开火端，必须同样跳过。
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	return IsValid(OwnerPawn) && OwnerPawn->IsLocallyControlled();
}

void AHitScanWeapon::Multicast_OnHitEffects_Implementation(FVector HitLocation, FRotator HitRotation,
	UPhysicalMaterial* HitPhysMat)
{
	if (ShouldSuppressMulticastHitEffects()) return;

	PlayHitEffectsAt(HitLocation, HitRotation, HitPhysMat);
}

void AHitScanWeapon::PlayHitEffectsAt(FVector HitLocation, FRotator HitRotation,
	UPhysicalMaterial* HitPhysMat)
{
	// Flesh 命中
	if (HitPhysMat == PM_Flesh)
	{
		if (IsValid(FleshImpactEffect) && IsValid(FleshImpactSound))
		{
			UGameplayStatics::SpawnEmitterAtLocation(GetWorld(), FleshImpactEffect, HitLocation, HitRotation);
			UGameplayStatics::PlaySoundAtLocation(GetWorld(), FleshImpactSound, HitLocation, HitRotation);
			return;
		}
	}
	
	// 兜底效果，默认水泥。
	if (IsValid(ImpactEffect) && IsValid(ImpactSound))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ImpactEffect, HitLocation, HitRotation);
		UGameplayStatics::PlaySoundAtLocation(GetWorld(), ImpactSound, HitLocation, HitRotation);
	}
}

