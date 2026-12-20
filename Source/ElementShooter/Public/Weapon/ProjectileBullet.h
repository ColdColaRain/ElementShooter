
#pragma once

#include "CoreMinimal.h"
#include "ElementBullet.h"
#include "Projectile.h"
#include "ProjectileBullet.generated.h"

UCLASS()
class ELEMENTSHOOTER_API AProjectileBullet : public AProjectile
{
	GENERATED_BODY()

public:
	AProjectileBullet();
	
	virtual void Tick(float DeltaTime) override;
	virtual void OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit) override;
protected:
	virtual void BeginPlay() override;

private:
	
	UPROPERTY(EditAnywhere)
	TSubclassOf<UDamageType> DamageTypeClass;

};
