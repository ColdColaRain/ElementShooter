
#include "Props/AirWall.h"

#include "Components/BoxComponent.h"
#include "ElementShooter.h"

AAirWall::AAirWall()
{
	PrimaryActorTick.bCanEverTick = false;

	WallBox = CreateDefaultSubobject<UBoxComponent>(TEXT("Wall Box"));
	RootComponent = WallBox;
	WallBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

	// Air wall: only blocks the dedicated SkeletalMesh channel; everything else is ignored.
	WallBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	WallBox->SetCollisionResponseToChannel(ECC_SkeletalMesh, ECR_Block);
}
