#pragma once

#include "CoreMinimal.h"
#include "NiagaraComponent.h"
#include "GameFramework/Actor.h"
#include "WeaponState.h"
#include "WeaponType.h"
#include "Interface/Highlightable.h"
#include "Weapon.generated.h"

class ALumine;
class ALuminePlayerController;
class ACasing;
class UWidgetComponent;
class USphereComponent;
class UArrowComponent;

UCLASS()
class ELEMENTSHOOTER_API AWeapon : public AActor, public IHighlightable
{
	GENERATED_BODY()

public:
	AWeapon();
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;

	
	virtual void Highlight_Implementation() override;
	virtual void UnHighlight_Implementation() override; 
	
	void ShowPickUpWidget(bool bShowWidget);
	void SetWeaponState(EWeaponState State);
	void Dropped();
	FORCEINLINE USphereComponent* GetAreaSphere() const {return AreaSphere;}
	FORCEINLINE USkeletalMeshComponent* GetWeaponMesh() const {return WeaponMesh;}
	FORCEINLINE UNiagaraComponent* GetMuzzleFlash() const {return MuzzleFlash;}
	FORCEINLINE float GetZoomedFOV() const {return ZoomedFOV;}
	/** 爆头伤害倍率：命中头部 HitBox 时伤害 × 该值。各武器蓝图可单独配置。 */
	FORCEINLINE float GetHeadshotMultiplier() const {return HeadshotMultiplier;}
	FORCEINLINE float GetZoomedInterpSpeed() const {return ZoomInterpSpeed;}
	FORCEINLINE float GetUnableToAimLength() const {return UnableToAimLength;}
	FORCEINLINE EWeaponState GetWeaponState() const {return WeaponState;}
	
	virtual void Fire(const FVector& HitTarget, FVector CharacterSpeed);
	FVector GetScatterDirection(const FVector& AimDir, float ConeHalfAngle);
	void PlayMuzzleSFX();
	void SpendRound();
	void SetHUDAmmo();
	void SetHUDWpnInfo();
	void SetHUDTotalAmmo();
	void PlayFireSound();
	void PlayEmptyFireSound();
	void PlayDrawSound();
	void AddAmmo(int32 AmmoToAdd);
	

	UFUNCTION()
	void OnRep_CurrentAmmo();
	
	UFUNCTION()
	void OnRep_TotalAmmo();
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Dropped();
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayHeadShotSFX(FVector HitLocation, ALumine* HitCharacter);
	
	// Textures for weapon crosshairs
	UPROPERTY(EditAnywhere)
	UTexture2D* CrosshairsCenter;
	
	UPROPERTY(EditAnywhere)
	UTexture2D* CrosshairsLeft;
	
	UPROPERTY(EditAnywhere)
	UTexture2D* CrosshairsRight;
	
	UPROPERTY(EditAnywhere)
	UTexture2D* CrosshairsTop;
	
	UPROPERTY(EditAnywhere)
	UTexture2D* CrosshairsBottom;
	
	UPROPERTY(EditAnywhere)
	UTexture2D* CrosshairNotValid;
	
	// Fire properties
	UPROPERTY(EditAnywhere)
	bool bIsAutomaticWeapon = true; 

	/** 爆头伤害倍率：命中头部 HitBox 时伤害 × 该值，默认 1.5。 */
	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	float HeadshotMultiplier = 1.5f;
	
	UPROPERTY(EditAnywhere)
	float FireDelay = 0.1f;
	
	// Recoil related
	UPROPERTY(EditAnywhere, Category="Recoil")
	FRotator RecoilPerShot = FRotator(0.2f, 0.12f, 0);
	
	UPROPERTY(EditAnywhere, Category="Recoil")
	float RecoilRecoverySpeed = 5.f;
	
	UPROPERTY(EditAnywhere, Category="Recoil")
	FRotator MaxRecoil = FRotator(6.f, 3.f, 0);
	
	FRotator RecoilOffset;
	
	UPROPERTY(VisibleAnywhere, ReplicatedUsing=OnRep_CurrentAmmo, Category="WeaponProperties")
	int32 CurrentAmmo;
	
	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	int32 MagCapacity;
	
	UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_TotalAmmo, Category="WeaponProperties")
	int32 TotalAmmo;
	
	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	FString WeaponInfo;
	
	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	EWeaponType WeaponType;
	
	UPROPERTY(EditAnywhere)
	TMap<EWeaponType, USoundBase*>WeaponDrawSoundMat;
	
	UPROPERTY()
	ALumine* LumineOwnerCharacter;
	
	UPROPERTY()
	ALuminePlayerController* LumineOwnerController;
	
	//	PLEASE SET TO FALSE IN RIFLE AND SMG
	UPROPERTY(Replicated, EditAnywhere, Category="WeaponProperties")
	bool bUseServerSideRewind = false;


protected:
	virtual void BeginPlay() override;
	virtual void OnRep_Owner() override;
	bool bIsOwnerControllerAvailable();
	
	UFUNCTION()
	void OnPingTooHigh(bool bIsHighPing);

	UFUNCTION()
	virtual void OnSphereOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& HitResult);
	
	UFUNCTION()
	void OnSphereEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

private:
	
	UFUNCTION()
	void OnRep_WeaponState();
	void BindHighPingDelegate();
	void UnbindHighPingDelegate();

	UPROPERTY(VisibleAnywhere, Category = "WeaponProperties")
	USkeletalMeshComponent* WeaponMesh;
	
	UPROPERTY(VisibleAnywhere, Category = "WeaponProperties")
	USphereComponent* AreaSphere;
	
	UPROPERTY(ReplicatedUsing = OnRep_WeaponState, VisibleAnywhere, Category = "WeaponProperties")
	EWeaponState WeaponState;
	
	UPROPERTY(EditAnywhere, Category = "WeaponProeprties")
	UWidgetComponent* PickUpWidget;
	
	UPROPERTY(EditAnywhere, Category = "WeaponProperties")
	TObjectPtr<UMaterialInterface> HighlightMaterial;
	
	UPROPERTY(VisibleAnywhere)
	UNiagaraComponent* MuzzleFlash;
	
	UPROPERTY(EditAnywhere, Category = "WeaponProperties")
	USoundBase* FireSound;
	
	UPROPERTY(EditAnywhere, Category = "WeaponProperties")
	USoundBase* EmptyFireSound;
	
	UPROPERTY(EditAnywhere)
	TSubclassOf<ACasing> CasingClass;
	
	UPROPERTY(EditAnywhere)
	float UnableToAimLength = 20.f;
		 
	UPROPERTY(VisibleAnywhere)
	UArrowComponent* EjectCasingArrow;
	
	FVector EjectCasingSpeed;
	
	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	float ShellEjectionImpulse = 10.f;
	
	UPROPERTY(EditAnywhere)
	float ZoomedFOV = 30.f;
	
	UPROPERTY(EditAnywhere)
	float ZoomInterpSpeed = 20.f;

};
