
#include "Weapon/ProjectileBullet.h"

#include "Character/Lumine.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Character.h"
#include "Weapon/Weapon.h"


AProjectileBullet::AProjectileBullet()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AProjectileBullet::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	FVector NormalImpulse, const FHitResult& Hit)
{
	// GetOwner LINK : Projectile -> EquippedWeapon -> Character(Lumine)
	
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	
	// 判断击中的是不是自己：如果是自己的话直接跳出。
	if (IsValid(OwnerCharacter) && OwnerCharacter == OtherActor)
	{
			return;
	}
	
	if (!IsPredictedProjectile() && IsValid(OwnerCharacter))
	{
		AController* OwnerController = OwnerCharacter->Controller;
		if (IsValid(OwnerController) && IsValid(DamageTypeClass) && HasAuthority())
		{
			// 爆头判定：命中点是否落在目标的头部 HitBox 内（Projectile 不走 rewind，只能几何检测）。
			ALumine* LumineTarget = Cast<ALumine>(OtherActor);
			const bool bHeadShot = IsValid(LumineTarget) && LumineTarget->IsPointInHeadShotBox(Hit.ImpactPoint);
			const float FinalDamage = bHeadShot ? Damage * HeadshotMultiplier : Damage;

			FVector HitDirection = (GetActorLocation() - Hit.ImpactPoint).GetSafeNormal();
			// 用真实命中结果结算，保留命中骨骼/部位信息，避免传空 FHitResult。
			
			if (bHeadShot) OwnerWeapon->Multicast_PlayHeadShotSFX(Hit.ImpactPoint, LumineTarget);
			
			UGameplayStatics::ApplyPointDamage(OtherActor, FinalDamage, HitDirection, Hit, OwnerController, this, DamageTypeClass);
		}
	}

	
	Super::OnHit(HitComp, OtherActor, OtherComp, NormalImpulse, Hit);
}

void AProjectileBullet::BeginPlay()
{
	Super::BeginPlay();
	
}

void AProjectileBullet::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

