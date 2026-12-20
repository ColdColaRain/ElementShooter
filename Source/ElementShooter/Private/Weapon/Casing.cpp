
#include "Weapon/Casing.h"

#include "Kismet/GameplayStatics.h"
#include "Weapon/Weapon.h"

ACasing::ACasing()
{
	PrimaryActorTick.bCanEverTick = true;
	
	CasingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Casing Mesh"));
	RootComponent = CasingMesh;
	CasingMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CasingMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	CasingMesh->SetSimulatePhysics(true);
	CasingMesh->SetEnableGravity(true);
	CasingMesh->SetNotifyRigidBodyCollision(true);

}


void ACasing::BeginPlay()
{
	Super::BeginPlay();
	CasingMesh->OnComponentHit.AddDynamic(this, &ACasing::OnHit);
}

void ACasing::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	FVector NormalImpulse, const FHitResult& Hit)
{
	if (IsValid(ShellSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, ShellSound, GetActorLocation());
		CasingMesh->SetNotifyRigidBodyCollision(false);
	}
	GetWorldTimerManager().SetTimer(CasingHitTimerHandle, this, &ACasing::DestroyCasing, 3.f, false);
}

void ACasing::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void ACasing::EjectCasing(FVector Impulse, FVector InitialVelocity)
{
	CasingEjectImpulse = Impulse;
	CasingMesh->SetPhysicsLinearVelocity(InitialVelocity);
	CasingMesh->AddImpulse(CasingEjectImpulse);
	//UE_LOG(LogTemp, Warning, TEXT(" Velocity : %s"), *InitialVelocity.ToString());
}

void ACasing::DestroyCasing()
{
	GetWorldTimerManager().ClearTimer(CasingHitTimerHandle);
	Destroy();
}

