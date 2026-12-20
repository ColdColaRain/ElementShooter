#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Projectile.generated.h"

class AWeapon;
class UNiagaraSystem;
class UNiagaraComponent;
class UProjectileMovementComponent;
class UBoxComponent;
class UPhysicalMaterial;

UCLASS()
class ELEMENTSHOOTER_API AProjectile : public AActor
{
	GENERATED_BODY()

public:
	AProjectile();
	virtual void Tick(float DeltaTime) override;
	virtual void Destroyed() override;

	/**
	 * 标记为本地视觉预测弹丸：由开火客户端本地 spawn，只播表现、不结算伤害、不参与复制。
	 * 必须在 BeginPlay 之前设置（用 SpawnActorDeferred + FinishSpawning），
	 * 这样 BeginPlay 才能据此绑定本地命中回调。
	 */
	void SetPredictedProjectile(bool bInPredicted) { bPredictedProjectile = bInPredicted; }
	bool IsPredictedProjectile() const { return bPredictedProjectile; }

	/** 爆头伤害倍率：由 spawn 它的武器在发射时传入，命中头部 HitBox 时伤害 × 该值。 */
	void SetHeadshotMultiplier(float InMultiplier) { HeadshotMultiplier = InMultiplier; }
	void SetOwnerWeapon(AWeapon* InWeapon) {OwnerWeapon = InWeapon;}
	
	UPROPERTY(EditAnywhere)
	float Damage = 20.f;

	/** 爆头伤害倍率（默认 1.5，由武器覆盖）。 */
	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	float HeadshotMultiplier = 1.5f;
	
	UPROPERTY(EditAnywhere, Category="Effects")
	UNiagaraSystem* Tracer;
	
	UPROPERTY(EditAnywhere, Category="Effects")
	UNiagaraSystem* ImpactEffect;
	
	UPROPERTY(EditAnywhere, Category="SFX")
	USoundBase* ImpactSound;
	
	// On Hit Phy Material
	UPROPERTY(EditAnywhere, Category="Physcis Material")
	UPhysicalMaterial* PM_Flesh;
	
	UPROPERTY(EditAnywhere, Category="Effects")
	UParticleSystem* FleshImpactEffect;
	
	UPROPERTY(EditAnywhere, Category="SFX")
	USoundBase* FleshImpactSound;

	
protected:
	virtual void BeginPlay() override;
	
	UFUNCTION()
	virtual void OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_OnHitEffects(FVector HitLocation, FRotator HitRotation, UPhysicalMaterial* HitPhysMat);

	/** 纯本地命中表现（从 Multicast_OnHitEffects 的实现抽出，供预测弹丸本地直接调用）。 */
	void PlayHitEffectsAt(FVector HitLocation, FRotator HitRotation, UPhysicalMaterial* HitPhysMat);
	
	bool ShouldSuppressVisuals() const;
	
	UPROPERTY()
	AWeapon* OwnerWeapon;

private:
	// 本地视觉预测弹丸标记，通过Spawn的时候打上标记。
	bool bPredictedProjectile = false;
	
	UPROPERTY(VisibleAnywhere)
	UProjectileMovementComponent* ProjectileMovementComponent;

	
	UPROPERTY(VisibleAnywhere)
	UNiagaraComponent* TracerComponent;
	
	UPROPERTY(EditAnywhere)
	UBoxComponent* CollisionBox;
	
	UPROPERTY(VisibleAnywhere)
	UStaticMeshComponent* ProjectileMesh;

};
