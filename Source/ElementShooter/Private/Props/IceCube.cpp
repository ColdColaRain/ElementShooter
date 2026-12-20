
#include "Props/IceCube.h"



AIceCube::AIceCube()
{
	PrimaryActorTick.bCanEverTick = true;
	
	bReplicates = true;
	IceCubeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ice Cube"));
	RootComponent = IceCubeMesh;
	IceCubeMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
}


void AIceCube::BeginPlay()
{
	Super::BeginPlay();
	
}

void AIceCube::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

