
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IceCube.generated.h"

UCLASS()
class ELEMENTSHOOTER_API AIceCube : public AActor
{
	GENERATED_BODY()

public:
	AIceCube();
	virtual void Tick(float DeltaTime) override;
	
protected:
	virtual void BeginPlay() override;

private:
	
	UPROPERTY(EditAnywhere)
	UStaticMeshComponent* IceCubeMesh;

};
