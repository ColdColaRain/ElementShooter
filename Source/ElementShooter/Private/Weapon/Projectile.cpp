

#include "Weapon/Projectile.h"

#include "ElementShooter.h"
#include "NiagaraFunctionLibrary.h"
#include "Character/Lumine.h"
#include "Components/BoxComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"


AProjectile::AProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	// If not replicated, then it would have authority on all machines, spawned independently
	// But if it is replicated, it spawned on  the server, propagated to all clients while server maintaining authority.
	// TO MAINTAIN AUTHORITY OVER THE BULLETS
	bReplicates = true;
	
	CollisionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("Collision Box"));
	RootComponent = CollisionBox;
	CollisionBox->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	CollisionBox->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionBox->SetCollisionResponseToChannel(ECC_SkeletalMesh, ECR_Block);
	CollisionBox->bReturnMaterialOnMove = true;
	
	ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Projectile Mesh"));
	ProjectileMesh->SetupAttachment(CollisionBox);
	ProjectileMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	
	/*
	TrailSystem = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Trail System"));
	TrailSystem->SetupAttachment(CollisionBox);
	TrailSystem->SetAutoActivate(false);
	*/
	
	ProjectileMovementComponent = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Projectile Movement"));
	ProjectileMovementComponent->bRotationFollowsVelocity = true;
	
}

void AProjectile::BeginPlay()
{
	Super::BeginPlay();

	// 开火客户端上的权威弹丸副本：本地已有预测弹丸在飞，把它整体隐藏（mesh + 拖尾），
	// 否则会出现双弹丸、双拖尾、双命中特效。命中表现由本地预测弹丸负责。
	if (ShouldSuppressVisuals())
	{
		SetActorHiddenInGame(true);
		return;
	}

	if (IsValid(Tracer))
	{
		TracerComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
			Tracer, GetRootComponent(), NAME_None, GetActorLocation(), GetActorRotation(), 
			EAttachLocation::KeepWorldPosition, true, true);
	}

	// 服务器权威弹丸结算命中；本地预测弹丸（客户端 spawn，LocalRole 即 Authority）绑定本地 OnHit 播表现。
	// 客户端上的权威副本（SimulatedProxy）不绑定，命中表现由服务器的 Multicast 负责。
	if (HasAuthority() || bPredictedProjectile)
	{
		CollisionBox->OnComponentHit.AddDynamic(this, &AProjectile::OnHit);
	}
}

void AProjectile::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	FVector NormalImpulse, const FHitResult& Hit)
{
	UPhysicalMaterial* HitPhysMat = Hit.PhysMaterial.Get();

	// 预测弹丸：只在本地播命中特效，绝不结算伤害。
	if (bPredictedProjectile)
	{
		PlayHitEffectsAt(Hit.ImpactPoint, Hit.ImpactNormal.Rotation(), HitPhysMat);
		Destroy();
		return;
	}

	// 服务器权威弹丸：组播命中特效，受击表现交给角色，再销毁（服务器权威）。
	Multicast_OnHitEffects(Hit.ImpactPoint, Hit.ImpactNormal.Rotation(), HitPhysMat);
	ALumine* Lumine = Cast<ALumine>(OtherActor);
	if (IsValid(Lumine))
	{
		Lumine->Multicast_Hit();
	}
	Destroy();
}

bool AProjectile::ShouldSuppressVisuals() const
{
	// 服务器（含 ListenServer 主机）永远正常播。
	if (HasAuthority()) return false;
	
	// 预测弹丸本身就是表现源，不能压制。
	if (bPredictedProjectile) return false;
	
	// 只压制"我自己开的火、服务器复制回来的权威副本"：其发起者是本地控制的角色。
	APawn* ShooterPawn = GetInstigator();
	if (!IsValid(ShooterPawn))
	{
		ShooterPawn = Cast<APawn>(GetOwner());
	}
	return IsValid(ShooterPawn) && ShooterPawn->IsLocallyControlled();
}

void AProjectile::Multicast_OnHitEffects_Implementation(FVector HitLocation, FRotator HitRotation, UPhysicalMaterial* HitPhysMat)
{
	// 开火客户端上：预测弹丸已经即时播过命中特效，服务器副本的组播不再重复播放。
	if (ShouldSuppressVisuals()) return;

	PlayHitEffectsAt(HitLocation, HitRotation, HitPhysMat);
}

void AProjectile::PlayHitEffectsAt(FVector HitLocation, FRotator HitRotation, UPhysicalMaterial* HitPhysMat)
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

void AProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void AProjectile::Destroyed()
{
	Super::Destroyed();
}

