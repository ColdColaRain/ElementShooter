#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AirWall.generated.h"

class UBoxComponent;

UCLASS()
class ELEMENTSHOOTER_API AAirWall : public AActor
{
	GENERATED_BODY()

public:
	AAirWall();

private:
	UPROPERTY(VisibleAnywhere)
	UBoxComponent* WallBox;

};
