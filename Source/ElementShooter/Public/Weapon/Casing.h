
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Casing.generated.h"

UCLASS()
class ELEMENTSHOOTER_API ACasing : public AActor
{
	GENERATED_BODY()

public:
	ACasing();
	virtual void Tick(float DeltaTime) override;
	
	void EjectCasing(FVector Impulse, FVector InitialVelocity);
	void DestroyCasing();
	
protected:
	virtual void BeginPlay() override;
	
	UFUNCTION()
	virtual void OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	
private:
	
	UPROPERTY(VisibleAnywhere)
	UStaticMeshComponent* CasingMesh;
	
	FVector CasingEjectImpulse;
	
	FTimerHandle CasingHitTimerHandle;
	
	UPROPERTY(EditAnywhere)
	USoundBase* ShellSound;
};
