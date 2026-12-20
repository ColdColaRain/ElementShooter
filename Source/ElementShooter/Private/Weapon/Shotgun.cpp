
#include "Weapon/Shotgun.h"

#include "NiagaraFunctionLibrary.h"
#include "Character/Lumine.h"
#include "Kismet/GameplayStatics.h"
#include "Weapon/HitScanWeapon.h"


AShotgun::AShotgun()
{
	PrimaryActorTick.bCanEverTick = true;
	
	bUseServerSideRewind = true;
}

void AShotgun::BeginPlay()
{
	Super::BeginPlay();
	
}

void AShotgun::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void AShotgun::Fire(const FVector& HitTarget, FVector CharacterSpeed)
{
	// 表现与扣弹交给基类，弹道与伤害由 ServerTracePellets 在服务器统一裁决。
	// 这样各端不会再各自随机散射，保证看到的弹着点与服务器结算一致。
	Super::Fire(HitTarget, CharacterSpeed);
}

TArray<FShotgunPelletHit> AShotgun::TracePellets(const FVector& HitTarget, bool bApplyDamage, AController* InstigatorController)
{
	TArray<FShotgunPelletHit> PelletHits;

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!IsValid(OwnerPawn)) return PelletHits;

	UWorld* World = GetWorld();
	if (!IsValid(World)) return PelletHits;

	const FTransform MuzzleTransform = GetMuzzleFlash()->GetComponentTransform();
	const FVector Start = MuzzleTransform.GetLocation();
	const FVector Direction = (HitTarget - Start).GetSafeNormal();
	// 适当延长探测长度。
	const float TraceDistance = (HitTarget - Start).Size() * 1.25f;

	PelletHits.Reserve(NumberOfPellets);

	for (int32 i = 0; i < NumberOfPellets; i++)
	{
		const FVector ScatterDir = GetScatterDirection(Direction, ShotgunScatterAngle);
		const FVector End = Start + ScatterDir * TraceDistance;

		FHitResult FireHit;
		World->LineTraceSingleByChannel(FireHit, Start, End, ECollisionChannel::ECC_Visibility);

		FShotgunPelletHit Pellet;
		Pellet.TrailEnd = FireHit.bBlockingHit ? FireHit.ImpactPoint : End;

		if (FireHit.bBlockingHit)
		{
			Pellet.ImpactPoint = FireHit.ImpactPoint;
			Pellet.bBlockingHit = true;

			ALumine* HitCharacter = Cast<ALumine>(FireHit.GetActor());
			Pellet.bHitFlesh = IsValid(HitCharacter);
			Pellet.HitCharacter = HitCharacter;

			// 伤害只由服务器权威链路结算；本地预测传 bApplyDamage=false，绝不在这里扣血。
			if (bApplyDamage && Pellet.bHitFlesh && IsValid(InstigatorController) && HasAuthority())
			{
				// 服务器本机开火（无 rewind）：对命中点做头部 HitBox 几何判定，头部弹丸乘爆头倍率。
				const bool bHeadShot = HitCharacter->IsPointInHeadShotBox(FireHit.ImpactPoint);
				const float FinalDamage = bHeadShot ? Damage * GetHeadshotMultiplier() : Damage;
				
				// 顺便直接Multicast播放SFX。
				if (bHeadShot) Multicast_PlayHeadShotSFX(FireHit.ImpactPoint, HitCharacter);
				
				UGameplayStatics::ApplyPointDamage(HitCharacter, FinalDamage, ScatterDir, FireHit, InstigatorController, this, DamageTypeClass);
			}
		}

		PelletHits.Add(Pellet);
	}

	return PelletHits;
}

TArray<FShotgunPelletHit> AShotgun::ServerTracePellets(const FVector& HitTarget, FVector CharacterSpeed,
	AController* InstigatorController, bool bApplyDamage)
{
	// 同一套 Trace 核心产出权威弹道表现；是否就地结算伤害由 CombatComponent 决定：
	// 主机本机开火（无延迟）直接结算；远程玩家交给 LagComp rewind 计分。
	return TracePellets(HitTarget, bApplyDamage, InstigatorController);
}

TArray<FShotgunPelletHit> AShotgun::PlayPredictedPelletEffects(const FVector& HitTarget, FVector CharacterSpeed)
{
	// 预测端立即用本地随机弹道播拖尾 / 命中特效，不等服务器 RTT。
	// bApplyDamage=false 保证本地只播表现、不结算伤害，避免与服务器权威伤害叠加。
	TArray<FShotgunPelletHit> Pellets = TracePellets(HitTarget, false, nullptr);
	PlayPelletEffects(Pellets);
	return Pellets;
}

void AShotgun::PlayPelletEffects(const TArray<FShotgunPelletHit>& PelletHits)
{
	UWorld* World = GetWorld();
	if (!IsValid(World)) return;

	// 拖尾起点取本地枪口变换，与客户端武器动画贴合；终点用服务器下发的命中结果。
	const FTransform MuzzleTransform = GetMuzzleFlash()->GetComponentTransform();

	for (const FShotgunPelletHit& Pellet : PelletHits)
	{
		UParticleSystemComponent* Ribbon = UGameplayStatics::SpawnEmitterAtLocation(World, RibbonTrail, MuzzleTransform);
		if (IsValid(Ribbon))
		{
			Ribbon->SetVectorParameter(FName("Target"), Pellet.TrailEnd);
		}

		if (!Pellet.bBlockingHit) continue;

		// 命中角色：血肉特效；否则兜底水泥特效。用服务器下发的 bHitFlesh 判定，
		// 不再依赖 UPhysicalMaterial 指针跨端比对。
		if (Pellet.bHitFlesh)
		{
			if (IsValid(FleshImpactEffect) && IsValid(FleshImpactSound))
			{
				UGameplayStatics::SpawnEmitterAtLocation(World, FleshImpactEffect, Pellet.ImpactPoint, FRotator::ZeroRotator);
				UGameplayStatics::PlaySoundAtLocation(World, FleshImpactSound, Pellet.ImpactPoint, FRotator::ZeroRotator);
				continue;
			}
		}

		if (IsValid(ImpactEffect) && IsValid(ImpactSound))
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, ImpactEffect, Pellet.ImpactPoint, FRotator::ZeroRotator);
			UGameplayStatics::PlaySoundAtLocation(World, ImpactSound, Pellet.ImpactPoint, FRotator::ZeroRotator);
		}
	}
}
