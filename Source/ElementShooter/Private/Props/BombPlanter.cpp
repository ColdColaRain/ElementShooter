
#include "Props/BombPlanter.h"

#include "Character/Lumine.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/WidgetComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"


ABombPlanter::ABombPlanter()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(true);
	
	BoxArea = CreateDefaultSubobject<UBoxComponent>(TEXT("Box Collision"));
	RootComponent = BoxArea;
	BoxArea->SetCollisionResponseToAllChannels(ECR_Ignore);
	BoxArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	
	BombPlanter = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bomb Planter"));
	BombPlanter->SetupAttachment(BoxArea);
	
	PlantBombWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("Plant Bomb Widget"));
	PlantBombWidget->SetupAttachment(BoxArea);
	PlantBombWidget->SetVisibility(false, true);
	
	BombPlanter->SetMaterial(1, NormalScreenMaterial);

}

void ABombPlanter::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME(ABombPlanter, PlanterState);
}

void ABombPlanter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}


void ABombPlanter::BeginPlay()
{
	Super::BeginPlay();
	
	BoxArea->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BoxArea->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	
	BoxArea->OnComponentBeginOverlap.AddDynamic(this, &ABombPlanter::OnBoxOverlap);
	BoxArea->OnComponentEndOverlap.AddDynamic(this, &ABombPlanter::OnBoxEndOverlap);
	
	ShowPlantWidget(false);

}

void ABombPlanter::OnBoxOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& HitResult)
{
	ALumine* Lumine = Cast<ALumine>(OtherActor);
	if (!IsValid(Lumine)) return;

	// 交互数据对服务器权威入口始终设置：表示"该玩家站在箱子旁"。
	// 真正的互动权限在 Equip_Action / Server_EquipButtonPressed 里用 CanInteract 二次判定。
	// Widget/Outline 不在这里显示，改由本地玩家 Tick 按权限驱动：
	// MatchState 切换（安放成功）不会重新触发 Overlap，Tick 才能及时刷新提示。
	Lumine->bAllowPlantBomb(true);
	Lumine->SetOverlappingBombPlanter(this);
}

void ABombPlanter::OnBoxEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	ALumine* Lumine = Cast<ALumine>(OtherActor);
	if (!IsValid(Lumine)) return;

	Lumine->bAllowPlantBomb(false);
	Lumine->SetOverlappingBombPlanter(nullptr);
	// Widget/Outline 的隐藏同样交给本地玩家 Tick，保证与显示判定同源。
}

void ABombPlanter::Highlight()
{
	BombPlanter->SetOverlayMaterial(HighlightMaterial);
}

void ABombPlanter::UnHighlight()
{
	BombPlanter->SetOverlayMaterial(nullptr);
}

void ABombPlanter::ShowPlantWidget(bool bShowWidget)
{
	if (!IsValid(PlantBombWidget)) return;
	
	PlantBombWidget->SetVisibility(bShowWidget);
}

void ABombPlanter::SetPlanterState(EBombPlanterState NewState)
{
	if (!HasAuthority()) return;
	// Only called on the server.
	PlanterState = NewState;
}

void ABombPlanter::SetScreenMatrial(UMaterialInterface* InMaterial)
{
	if (IsValid(InMaterial))
	{
		BombPlanter->SetMaterial(1, InMaterial);
	}

}

void ABombPlanter::OnRep_PlanterState()
{
	
}

void ABombPlanter::Multicast_PlayPlantedWarningFX_Implementation()
{
	if (IsValid(PlantedWarningSound))
	{
		PlantedWarningAudioComponent = UGameplayStatics::SpawnSoundAtLocation(this, PlantedWarningSound, 
			GetActorLocation(), FRotator::ZeroRotator);
	}
	
	if (IsValid(PlantedScreenMaterial))
	{
		BombPlanter->SetMaterial(1, PlantedScreenMaterial);
	}
}


void ABombPlanter::Multicast_StopPlantedWarningFX_Implementation()
{
	if (PlantedWarningAudioComponent.IsValid())
	{
		PlantedWarningAudioComponent.Get()->Stop();
	}
	PlantedWarningAudioComponent.Reset();
	
	if (IsValid(NormalScreenMaterial))
	{
		BombPlanter->SetMaterial(1, NormalScreenMaterial);
	}
}



