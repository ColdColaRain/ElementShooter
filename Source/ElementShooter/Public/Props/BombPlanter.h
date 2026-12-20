
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BombPlanter.generated.h"

UENUM(BlueprintType)
enum class EBombPlanterState : uint8
{
	EBPS_Idle,       
	EBPS_Planting,   
	EBPS_Planted,   
	EBPS_Defusing   
};


class UWidgetComponent;
class UBoxComponent;

UCLASS()
class ELEMENTSHOOTER_API ABombPlanter : public AActor
{
	GENERATED_BODY()

public:
	ABombPlanter();
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	
	void Highlight();
	void UnHighlight();
	void ShowPlantWidget(bool bShowWidget);
	void SetPlanterState(EBombPlanterState NewState);
	void SetScreenMatrial(UMaterialInterface* InMaterial);
	
	FORCEINLINE EBombPlanterState GetPlanterState() const { return PlanterState; }
	FORCEINLINE USoundBase* GetPlantingSound() const {return PlantingSound;}
	FORCEINLINE USoundBase* GetDefusingSound() const {return DefusingSound;}
	
	UFUNCTION()
	void OnRep_PlanterState();
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayPlantedWarningFX();
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_StopPlantedWarningFX();
	
protected:
	virtual void BeginPlay() override;
	
	UFUNCTION()
	virtual void OnBoxOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& HitResult);
	
	UFUNCTION()
	void OnBoxEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

private:
	
	UPROPERTY(VisibleAnywhere)
	UBoxComponent* BoxArea;
	
	UPROPERTY(VisibleAnywhere)
	UStaticMeshComponent* BombPlanter;
	
	UPROPERTY(EditAnywhere, Category="Outline")
	UMaterialInterface* HighlightMaterial;
	
	UPROPERTY(EditAnywhere)
	UWidgetComponent* PlantBombWidget;
	
	UPROPERTY(ReplicatedUsing = OnRep_PlanterState)
	EBombPlanterState PlanterState = EBombPlanterState::EBPS_Idle;
	
	UPROPERTY(EditAnywhere)
	USoundBase* PlantingSound;
	
	UPROPERTY(EditAnywhere)
	USoundBase* DefusingSound;
	
	UPROPERTY(EditAnywhere)
	USoundBase* PlantedWarningSound;
		
	UPROPERTY(EditAnywhere)
	UMaterialInterface* NormalScreenMaterial;
	
	UPROPERTY(EditAnywhere)
	UMaterialInterface* PlantedScreenMaterial;
	
	TWeakObjectPtr<UAudioComponent> PlantedWarningAudioComponent;
	
};
