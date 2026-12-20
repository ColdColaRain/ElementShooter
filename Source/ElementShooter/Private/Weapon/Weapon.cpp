#include "Weapon/Weapon.h"

#include "Character/Lumine.h"
#include "Components/ArrowComponent.h"
#include "Components/SphereComponent.h"
#include "Components/WidgetComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "PlayerController/LuminePlayerController.h"
#include "Weapon/Casing.h"


AWeapon::AWeapon()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	
	WeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponMesh"));
	SetRootComponent(WeaponMesh);
	
	MuzzleFlash = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Muzzle Flash"));
	MuzzleFlash->SetupAttachment(WeaponMesh);
	MuzzleFlash->SetAutoActivate(false);
	
	WeaponMesh->SetCollisionResponseToAllChannels(ECR_Block);
	WeaponMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); 
	
	AreaSphere = CreateDefaultSubobject<USphereComponent>(TEXT("AreaSphere"));
	AreaSphere->SetupAttachment(GetRootComponent());
	// We only want to enable collision on the server
	AreaSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	AreaSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	
	PickUpWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("PickUpWidget"));
	PickUpWidget->SetupAttachment(GetRootComponent());
	
	EjectCasingArrow = CreateDefaultSubobject<UArrowComponent>(TEXT("Eject Arrow"));
	EjectCasingArrow->SetupAttachment(GetRootComponent());
}

void AWeapon::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME(AWeapon, WeaponState);
	DOREPLIFETIME(AWeapon, CurrentAmmo);
	DOREPLIFETIME(AWeapon, TotalAmmo);
	DOREPLIFETIME_CONDITION(AWeapon, bUseServerSideRewind, COND_OwnerOnly);
}

void AWeapon::BeginPlay()
{
	Super::BeginPlay();
	
	if (IsValid(PickUpWidget))
	{
		PickUpWidget->SetVisibility(false);
	}
	
	if (HasAuthority())
	{
		CurrentAmmo = MagCapacity;
	}
	
	AreaSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	AreaSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		
	// Add the callback function
	AreaSphere->OnComponentBeginOverlap.AddDynamic(this, &AWeapon::OnSphereOverlap);
	AreaSphere->OnComponentEndOverlap.AddDynamic(this, &AWeapon::OnSphereEndOverlap);
}

void AWeapon::Fire(const FVector& HitTarget, FVector CharacterSpeed)
{
	//	Now the Fire Function is safe to call locally.
	PlayMuzzleSFX();
	PlayFireSound();
	
	if (HasAuthority())
	{
		SpendRound();
	}
	
	if (IsValid(CasingClass) && IsValid(EjectCasingArrow))
	{
		FTransform CasingTransform = EjectCasingArrow->GetComponentTransform();
		FVector EjectDirection = CasingTransform.GetUnitAxis(EAxis::X);
		FVector Impulse = EjectDirection * ShellEjectionImpulse;
		UWorld* World = GetWorld();
		if (!IsValid(World)) return;

		ACasing* Casing = World->SpawnActor<ACasing>(CasingClass, CasingTransform.GetLocation(), CasingTransform.GetRotation().Rotator());
		if (!IsValid(Casing)) return;
		// UE_LOG(LogTemp, Warning, TEXT("Valid"))
		Casing->EjectCasing(Impulse, CharacterSpeed);
	}
}

FVector AWeapon::GetScatterDirection(const FVector& AimDir, float ConeHalfAngle)
{
	if (ConeHalfAngle <= 0.f) return AimDir.GetSafeNormal();

	float ConeHalfRad = FMath::DegreesToRadians(ConeHalfAngle);
	float CosTheta = FMath::Cos(FMath::RandRange(0.f, ConeHalfRad));
	float SinTheta = FMath::Sqrt(1.f - CosTheta * CosTheta);
	float Phi = FMath::RandRange(0.f, 2 * PI);

	FVector LocalDir(
			CosTheta,
			SinTheta * FMath::Cos(Phi),
			SinTheta * FMath::Sin(Phi)
		);
	
	FRotator Rot = AimDir.ToOrientationRotator();
	return Rot.RotateVector(LocalDir).GetSafeNormal();
}

void AWeapon::PlayMuzzleSFX()
{
	if (!IsValid(MuzzleFlash)) return;
	
	MuzzleFlash->Activate();
}

void AWeapon::SpendRound()
{
	// Let Server do the subtraction.
	CurrentAmmo = FMath::Clamp(CurrentAmmo - 1, 0.f, MagCapacity);
	
	SetHUDAmmo();
}

void AWeapon::OnRep_CurrentAmmo()
{
	SetHUDAmmo();
}

void AWeapon::OnRep_TotalAmmo()
{
	SetHUDTotalAmmo();
}


void AWeapon::OnRep_Owner()
{
	// Called on the client when the owner changed.
	Super::OnRep_Owner();
	
	if (Owner == nullptr)
	{
		LumineOwnerController = nullptr;
		LumineOwnerCharacter = nullptr;
	}
	else
	{
		SetHUDAmmo();
		SetHUDWpnInfo();
		SetHUDTotalAmmo();
	}
	
}

bool AWeapon::bIsOwnerControllerAvailable()
{
	LumineOwnerCharacter = LumineOwnerCharacter == nullptr? Cast<ALumine>(GetOwner()) : LumineOwnerCharacter;
	if (!IsValid(LumineOwnerCharacter)) return false;
	
	LumineOwnerController = LumineOwnerController == nullptr? Cast<ALuminePlayerController>(LumineOwnerCharacter->Controller) : LumineOwnerController;
	if (!IsValid(LumineOwnerController)) return false;
	return true;
}

void AWeapon::OnPingTooHigh(bool bIsHighPing)
{
	// Ping too high -> No Rewind!
	bUseServerSideRewind = !bIsHighPing;
}

void AWeapon::SetHUDAmmo()
{
	if (bIsOwnerControllerAvailable())
	{
		LumineOwnerController->SetHUDWeaponAmmo(CurrentAmmo);
	}

}

void AWeapon::SetHUDWpnInfo()
{
	if (bIsOwnerControllerAvailable())
	{
		LumineOwnerController->SetHUDWeaponInfo(WeaponInfo);
	}
	

}

void AWeapon::SetHUDTotalAmmo()
{
	if (bIsOwnerControllerAvailable())
	{
		LumineOwnerController->SetHUDWeaponTotalAmmo(TotalAmmo);
	}
}

void AWeapon::PlayFireSound()
{
	if (!IsValid(FireSound)) return;

	UGameplayStatics::PlaySoundAtLocation(this, FireSound, GetActorLocation(), GetActorRotation());
}

void AWeapon::PlayEmptyFireSound()
{
	if (!IsValid(EmptyFireSound)) return;

	UGameplayStatics::PlaySoundAtLocation(this, EmptyFireSound, GetActorLocation(), GetActorRotation());
}

void AWeapon::PlayDrawSound()
{
	USoundBase** FoundDrawSound = WeaponDrawSoundMat.Find(WeaponType);
	USoundBase* OutDrawSound = FoundDrawSound? *FoundDrawSound : nullptr;
	if (!IsValid(OutDrawSound)) return;
	
	UGameplayStatics::PlaySoundAtLocation(this, OutDrawSound, GetActorLocation(), GetActorRotation());
}

void AWeapon::AddAmmo(int32 AmmoToAdd)
{
	CurrentAmmo = FMath::Clamp(CurrentAmmo + AmmoToAdd, 0, MagCapacity);
	SetHUDAmmo();
}

void AWeapon::OnSphereOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& HitResult)
{
	ALumine* Lumine = Cast<ALumine>(OtherActor);
	if (!IsValid(Lumine)) return;
	
	Lumine->SetOverlappingWeapon(this);
	
}

void AWeapon::OnSphereEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	ALumine* Lumine = Cast<ALumine>(OtherActor);
	if (!IsValid(Lumine)) return;
	
	Lumine->SetOverlappingWeapon(nullptr);
}

void AWeapon::OnRep_WeaponState()
{
	// This will be called when the variable changes.
	// This take care of the client.
	switch (WeaponState)
	{
	case EWeaponState::EWS_Equipped:
		ShowPickUpWidget(false);
		UnHighlight_Implementation();
		WeaponMesh->SetSimulatePhysics(false);
		WeaponMesh->SetEnableGravity(false);
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		break;
	case EWeaponState::EWS_Dropped:
		WeaponMesh->SetSimulatePhysics(true);
		WeaponMesh->SetEnableGravity(true);
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		break;
	}
}


void AWeapon::SetWeaponState(EWeaponState State)
{
	// If the weapon state changes, the OnRep function will be called.
	WeaponState = State; 
	// This is what going to set on the server & client.
	switch (WeaponState)
	{
	case EWeaponState::EWS_Equipped:
		ShowPickUpWidget(false);
		UnHighlight_Implementation();
		AreaSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		WeaponMesh->SetSimulatePhysics(false);
        WeaponMesh->SetEnableGravity(false);
        WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BindHighPingDelegate();
		break;
	case EWeaponState::EWS_Dropped:
		if (HasAuthority())
		{
			AreaSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);	
		}
		WeaponMesh->SetSimulatePhysics(true);
		WeaponMesh->SetEnableGravity(true);
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		UnbindHighPingDelegate();
		break;
	}
	

}

void AWeapon::Dropped()
{
	// 保证这个函数在Server执行。
	Multicast_Dropped_Implementation();

	SetOwner(nullptr);
	LumineOwnerCharacter = nullptr;
	LumineOwnerController = nullptr;

	SetWeaponState(EWeaponState::EWS_Dropped);
}

void AWeapon::BindHighPingDelegate()
{
	if (bIsOwnerControllerAvailable() && HasAuthority() && bUseServerSideRewind)
	{
		if (!LumineOwnerController->HighPingDelegate.IsBound())
		{
			LumineOwnerController->HighPingDelegate.AddDynamic(this, &AWeapon::OnPingTooHigh);
		}
	}
}

void AWeapon::UnbindHighPingDelegate()
{
	if (bIsOwnerControllerAvailable() && HasAuthority() && bUseServerSideRewind)
	{
		if (LumineOwnerController->HighPingDelegate.IsBound())
		{
			LumineOwnerController->HighPingDelegate.RemoveDynamic(this, &AWeapon::OnPingTooHigh);
		}
	}
}

void AWeapon::Multicast_Dropped_Implementation()
{
	// 做视觉效果，所有的客户端都应该出现Detach。
	FDetachmentTransformRules TransformRules(EDetachmentRule::KeepWorld, true);
	WeaponMesh->DetachFromComponent(TransformRules);
}

void AWeapon::Multicast_PlayHeadShotSFX_Implementation(FVector HitLocation, ALumine* HitCharacter)
{
	if (IsValid(HitCharacter))
	{
		HitCharacter->PlayHeadShotEffects(HitLocation);
	}
}

void AWeapon::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void AWeapon::Highlight_Implementation()
{
	IHighlightable::Highlight_Implementation();
	
	WeaponMesh->SetOverlayMaterial(HighlightMaterial);
}

void AWeapon::UnHighlight_Implementation()
{
	IHighlightable::UnHighlight_Implementation();
	
	WeaponMesh->SetOverlayMaterial(nullptr);
}

void AWeapon::ShowPickUpWidget(bool bShowWidget)
{
	if (!IsValid(PickUpWidget)) return;
	
	PickUpWidget->SetVisibility(bShowWidget);
}


