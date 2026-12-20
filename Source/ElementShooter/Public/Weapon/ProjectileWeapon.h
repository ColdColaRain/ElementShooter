
#pragma once

#include "CoreMinimal.h"
#include "Weapon.h"
#include "ProjectileWeapon.generated.h"

class AProjectile;

UCLASS()
class ELEMENTSHOOTER_API AProjectileWeapon : public AWeapon
{
	GENERATED_BODY()

public:
	AProjectileWeapon();
	virtual void Tick(float DeltaTime) override;
	
	virtual void Fire(const FVector& HitTarget, FVector CharacterSpeed) override;
	
	float ScatterAngle;
	
	UPROPERTY(EditAnywhere)
	float MinScatterAngle = 0.f;
	
	UPROPERTY(EditAnywhere)
	float MaxScatterAngle = 1.5f;
	
protected:
	virtual void BeginPlay() override;

private:
	
	UPROPERTY(EditAnywhere);
	TSubclassOf<AProjectile> ProjectileClass;
};
