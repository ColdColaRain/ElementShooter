
#pragma once

#include "CoreMinimal.h"
#include "Weapon.h"
#include "HitScanWeapon.generated.h"

UCLASS()
class ELEMENTSHOOTER_API AHitScanWeapon : public AWeapon
{
	GENERATED_BODY()

public:
	AHitScanWeapon();
	virtual void Tick(float DeltaTime) override;
	
	virtual void Fire(const FVector& HitTarget, FVector CharacterSpeed) override;
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_OnHitEffects(FVector HitLocation, FRotator HitRotation, UPhysicalMaterial* HitPhysMat);
	
	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	float Damage = 20.f;
		
	UPROPERTY(EditAnywhere)
	TSubclassOf<UDamageType> DamageTypeClass;
	
protected:
	virtual void BeginPlay() override;

private:

	/** 纯本地命中表现：开火端预测表现直接调用，不走 NetMulticast。 */
	void PlayHitEffectsAt(FVector HitLocation, FRotator HitRotation, UPhysicalMaterial* HitPhysMat);

	/** 是否为本地开火端：该端已本地预测播过，服务器 Multicast 回到它时要跳过，避免双播。 */
	bool ShouldSuppressMulticastHitEffects() const;

	UPROPERTY(EditAnywhere, Category="Effects")
	UParticleSystem* RibbonTrail;
	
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
};
