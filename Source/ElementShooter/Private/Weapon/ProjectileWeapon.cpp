
#include "Weapon/ProjectileWeapon.h"
#include "Weapon/Projectile.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

AProjectileWeapon::AProjectileWeapon()
{
	PrimaryActorTick.bCanEverTick = true;
	
	
}

void AProjectileWeapon::BeginPlay()
{
	Super::BeginPlay();
	
}

void AProjectileWeapon::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void AProjectileWeapon::Fire(const FVector& HitTarget, FVector CharacterSpeed)
{
	Super::Fire(HitTarget, CharacterSpeed);

	APawn* InstigatorPawn = Cast<APawn>(GetOwner());
	UWorld* World = GetWorld();
	if (!IsValid(ProjectileClass) || !IsValid(World) || !IsValid(InstigatorPawn)) return;

	// 计算发射方向：枪口 → 目标，叠加后坐力偏移与散射。
	FTransform MuzzleTransform = GetMuzzleFlash()->GetComponentTransform();
	FVector VFromMuzzleToTarget = HitTarget - MuzzleTransform.GetLocation();
	VFromMuzzleToTarget.Normalize();

	FRotator BaseAimRot = VFromMuzzleToTarget.Rotation();
	FRotator FinalAimRot = BaseAimRot + RecoilOffset;
	FVector FinalDirection = GetScatterDirection(FinalAimRot.Vector(), ScatterAngle);

	// 只有服务器与开火客户端需要 spawn 弹丸；其他客户端等服务器权威弹丸复制过来。
	const bool bIsServer = HasAuthority();
	const bool bIsFiringClient = !HasAuthority() && InstigatorPawn->IsLocallyControlled();
	if (!bIsServer && !bIsFiringClient) return;

	const FTransform SpawnTransform(FinalDirection.Rotation(), MuzzleTransform.GetLocation());

	// Deferred spawn：在 BeginPlay 之前设置预测标记。延迟生成 Actor，对象先被创建出来，但不会立刻执行 BeginPlay，
	// 你可以在它BeginPlay之前先改它的属性、打标记，全部配置完，
	// 再手动FinishSpawning来触发它的 BeginPlay 。
	// 预测弹丸还必须在 FinishSpawning（即复制注册）之前关闭复制，保证它纯本地、不发给任何端。
	AProjectile* Projectile = World->SpawnActorDeferred<AProjectile>(
		ProjectileClass, SpawnTransform, GetOwner(), InstigatorPawn,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!IsValid(Projectile)) return;

	if (bIsFiringClient)
	{
		// 开火客户端：纯本地视觉预测弹丸，立即播拖尾/命中特效，不复制、不结算伤害。
		Projectile->SetPredictedProjectile(true);
		Projectile->SetReplicates(false);
	}

	// 把武器配置的爆头倍率传给弹丸，命中头部 HitBox 时由弹丸自身结算倍率伤害。
	Projectile->SetHeadshotMultiplier(GetHeadshotMultiplier());
	Projectile->SetOwnerWeapon(this);

	Projectile->FinishSpawning(SpawnTransform);
}

