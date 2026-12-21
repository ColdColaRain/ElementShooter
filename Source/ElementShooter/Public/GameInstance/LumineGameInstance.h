#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "LumineGameInstance.generated.h"

UCLASS()
class ELEMENTSHOOTER_API ULumineGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	
	UPROPERTY(EditAnywhere, Category="Settings", meta=(ClampMin="0.1", ClampMax="3.0"))
	float LookSensitivity = 1.0f;
	
	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetLookSensitivity(float InValue);

	UFUNCTION(BlueprintPure, Category="Settings")
	float GetLookSensitivity() const { return LookSensitivity; }
};
