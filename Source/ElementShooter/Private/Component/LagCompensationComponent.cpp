
#include "Component/LagCompensationComponent.h"

#include "Character/Lumine.h"
#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Weapon/HitScanWeapon.h"
#include "Weapon/Shotgun.h"


ULagCompensationComponent::ULagCompensationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}


void ULagCompensationComponent::BeginPlay()
{
	Super::BeginPlay();

}


void ULagCompensationComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                              FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	HandleFramePackage();
	
}

void  ULagCompensationComponent::HandleFramePackage()
{
	if (!IsValid(Character) || !Character->HasAuthority()) return;
	
	// 当链表太小的时候，先创建一个节点（保证头尾不同）
	if (FrameHistory.Num() <= 1)
	{
		FFramePackage ThisFrame;
		SaveFramePackage(ThisFrame);
		FrameHistory.AddHead(ThisFrame);
	}
	else
	{
		// 双向链表：最新的时间减去最老的时间。
		float HistoryLength = FrameHistory.GetHead()->GetValue().Time - FrameHistory.GetTail()->GetValue().Time;
		while (HistoryLength > MaxRecordTime)
		{
			// 拥有太多的FramePackage，溢出的需要从链表中持续删除，直到不再溢出。
			FrameHistory.RemoveNode(FrameHistory.GetTail());
			HistoryLength = FrameHistory.GetHead()->GetValue().Time - FrameHistory.GetTail()->GetValue().Time;
		}
		// 不再溢出后，继续添加最新的FrameInfo到链表当中。
		FFramePackage ThisFrame;
		SaveFramePackage(ThisFrame);
		FrameHistory.AddHead(ThisFrame);
		
		//ShowFramePackage(ThisFrame, FColor::Cyan);
	}
}

FFramePackage ULagCompensationComponent::GetFrameToCheck(ALumine* HitCharacter, float HitTime)
{
	if (!IsValid(HitCharacter)) return FFramePackage();
	ULagCompensationComponent* LagComp = HitCharacter->GetLagCompensationComponent();
	if (LagComp->FrameHistory.GetHead() == nullptr || LagComp->FrameHistory.GetTail() == nullptr) return FFramePackage();
	
	// Frame package that we check to verify a hit.
	FFramePackage FrameToCheck;
	bool bShouldInterpolate = true;
	
	// Frame history from the HitCharacter.
	const TDoubleLinkedList<FFramePackage>& History = LagComp->FrameHistory;
	
	const float OldestHistoryTime = History.GetTail()->GetValue().Time;
	const float NewestHistoryTime = History.GetHead()->GetValue().Time;
	if (OldestHistoryTime > HitTime)
	{
		// Too laggy to do server side rewind.
		return FFramePackage();
	}
	if (OldestHistoryTime == HitTime)
	{
		FrameToCheck = History.GetTail()->GetValue();
		bShouldInterpolate = false;
	}
	if (NewestHistoryTime <= HitTime)
	{
		FrameToCheck = History.GetHead()->GetValue();
		bShouldInterpolate = false;
	}
	
	auto Younger = History.GetHead();
	auto Older = Younger;
	while (Older->GetValue().Time > HitTime)
	{
		if (Older->GetNextNode() == nullptr)
		{
			break;
		}
		Older = Older->GetNextNode();
		if (Older->GetValue().Time > HitTime)
		{
			// 双指针同步，方便获取区间。
			Younger = Older;
		}
	}
	if (Older->GetValue().Time == HitTime)
	{
		FrameToCheck = Older->GetValue();
		bShouldInterpolate = false;
	}
	
	// Interpolate between older and younger.
	if (bShouldInterpolate)
	{
		FrameToCheck = InterpBetweenFrames(Older->GetValue(), Younger->GetValue(), HitTime);
	}
	
	// 还是传入时间（虽然没用上），但是保证所有值都被初始化。
	FrameToCheck.Time = 0.f;
	
	return FrameToCheck;
}

void ULagCompensationComponent::SaveFramePackage(FFramePackage& Package)
{
	Character = IsValid(Character)? Cast<ALumine>(GetOwner()) : Character;
	if (!IsValid(Character)) return;
	
	Package.Time = GetWorld()->GetTimeSeconds();
	for (auto& BoxEntry : Character->HitCollisionBoxes)
	{
		FBoxInformation BoxInformation;
		BoxInformation.Location = BoxEntry.Value->GetComponentLocation();
		BoxInformation.Rotation = BoxEntry.Value->GetComponentRotation();
		BoxInformation.BoxExtent = BoxEntry.Value->GetUnscaledBoxExtent();
		
		Package.HitBoxInfo.Add(BoxEntry.Key, BoxInformation);
	}
}

FFramePackage ULagCompensationComponent::InterpBetweenFrames(const FFramePackage& OlderFramePackage,
	const FFramePackage& YoungerFramePackage, float HitTime)
{
	const float Distance = YoungerFramePackage.Time - OlderFramePackage.Time;
	const float InterpFraction = FMath::Clamp((HitTime - OlderFramePackage.Time) / Distance, 0.f, 1.f);
	
	FFramePackage InterpFramePackage;
	InterpFramePackage.Time = HitTime;
	
	for (auto& YoungerEntry : YoungerFramePackage.HitBoxInfo)
	{
		// FOR LOOP : GOING THROUGH ALL THE BOXES.
		
		// ----|--------|-------|-------<Rewind Direction<----
		//   Older HitTIme Younger
		
		// Get the Name of the BoxInfo.
		const FName& BoxInfoName = YoungerEntry.Key;
		
		// Get the Older and Younger Boxes.
		const FBoxInformation& OlderBox = OlderFramePackage.HitBoxInfo[BoxInfoName];
		const FBoxInformation& YoungerBox = YoungerEntry.Value;
		FBoxInformation InterpBoxInfo;
		
		// Do Interpolation.
		InterpBoxInfo.Location = FMath::VInterpTo(OlderBox.Location, YoungerBox.Location, 1.f, InterpFraction);
		InterpBoxInfo.Rotation = FMath::RInterpTo(OlderBox.Rotation, YoungerBox.Rotation, 1.f, InterpFraction);
		InterpBoxInfo.BoxExtent = YoungerBox.BoxExtent;
		
		// Add to the new BoxInfo
		InterpFramePackage.HitBoxInfo.Add(BoxInfoName, InterpBoxInfo);
		
	}
	
	return InterpFramePackage;
}

FServerSideRewindResult ULagCompensationComponent::ConfirmHit(const FFramePackage& Package, ALumine* HitCharacter,
	const FVector_NetQuantize& TraceStart, const FVector_NetQuantize HitLocation)
{
	if (!IsValid(HitCharacter)) return FServerSideRewindResult();
	
	FFramePackage CurrentFramePackage;
	// Cache the rotation and location box of all time available.
	CacheBoxProperties(HitCharacter, CurrentFramePackage);
	// Move the cached boxes to the designated box location.
	MoveBoxes(HitCharacter, Package);
	// Disable the Character's Collision.
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::NoCollision);
	
	// Enable collision for the head first.
	UBoxComponent* HeadBox = HitCharacter->HitCollisionBoxes[FName("head")];
	HeadBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	HeadBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	FHitResult ConfirmHitResult;
	const FVector TraceEnd = TraceStart + (HitLocation - TraceStart) * 1.25f;
	GetWorld()->LineTraceSingleByChannel(ConfirmHitResult, TraceStart, TraceEnd, ECC_Visibility);
	if (ConfirmHitResult.bBlockingHit)
	{
		// We hit the head, return early.
		ResetBoxes(HitCharacter, CurrentFramePackage);
		EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
		return FServerSideRewindResult{.BHitConfirmed = true, .bHeadShot = true};
	}
	else
	{
		// Trace against the rest of the boxes.
		for (auto& HitBoxEntry : HitCharacter->HitCollisionBoxes)
		{
			if (HitBoxEntry.Value == nullptr)
			{
				continue;
			}
			
			HitBoxEntry.Value->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			HitBoxEntry.Value->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		}
	}
	
	GetWorld()->LineTraceSingleByChannel(ConfirmHitResult, TraceStart, TraceEnd, ECC_Visibility);
	if (ConfirmHitResult.bBlockingHit)
	{
		// Hit the rest of the body.
		ResetBoxes(HitCharacter, CurrentFramePackage);
		EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
		return FServerSideRewindResult{.BHitConfirmed = true, .bHeadShot = false};
	}
	
	// Got a miss.
	ResetBoxes(HitCharacter, CurrentFramePackage);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
	return FServerSideRewindResult{.BHitConfirmed = false, .bHeadShot = false};
}

void ULagCompensationComponent::CacheBoxProperties(ALumine* HitCharacter, FFramePackage& OutFramePackage)
{
	if (!IsValid(HitCharacter)) return;
	
	for (auto& HitBoxEntry : HitCharacter->HitCollisionBoxes)
	{
		if (HitBoxEntry.Value == nullptr)
		{
			continue;
		}
		
		FBoxInformation BoxInfo;
		BoxInfo.Location = HitBoxEntry.Value->GetComponentLocation();
		BoxInfo.Rotation = HitBoxEntry.Value->GetComponentRotation();
		BoxInfo.BoxExtent = HitBoxEntry.Value->GetUnscaledBoxExtent();
		OutFramePackage.HitBoxInfo.Add(HitBoxEntry.Key, BoxInfo);
	}
}

void ULagCompensationComponent::MoveBoxes(ALumine* HitCharacter, const FFramePackage& Package)
{
	if (!IsValid(HitCharacter)) return;
	
	for (auto& HitBoxEntry : HitCharacter->HitCollisionBoxes)
	{
		if (HitBoxEntry.Value == nullptr)
		{
			continue;
		}
		
		HitBoxEntry.Value->SetWorldLocation(Package.HitBoxInfo[HitBoxEntry.Key].Location);
		HitBoxEntry.Value->SetWorldRotation(Package.HitBoxInfo[HitBoxEntry.Key].Rotation);
		HitBoxEntry.Value->SetBoxExtent(Package.HitBoxInfo[HitBoxEntry.Key].BoxExtent);
	}
	
}

void ULagCompensationComponent::ResetBoxes(ALumine* HitCharacter, const FFramePackage& Package)
{
	if (!IsValid(HitCharacter)) return;
	
	for (auto& HitBoxEntry : HitCharacter->HitCollisionBoxes)
	{
		if (HitBoxEntry.Value == nullptr)
		{
			continue;
		}
		
		HitBoxEntry.Value->SetWorldLocation(Package.HitBoxInfo[HitBoxEntry.Key].Location);
		HitBoxEntry.Value->SetWorldRotation(Package.HitBoxInfo[HitBoxEntry.Key].Rotation);
		HitBoxEntry.Value->SetBoxExtent(Package.HitBoxInfo[HitBoxEntry.Key].BoxExtent);
		HitBoxEntry.Value->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void ULagCompensationComponent::EnableCharacterMeshCollision(ALumine* HitCharacter,
	ECollisionEnabled::Type CollisionEnabled)
{
	if (!IsValid(HitCharacter) || !IsValid(HitCharacter->GetMesh())) return;
	
	HitCharacter->GetMesh()->SetCollisionEnabled(CollisionEnabled);
}

FServerSideRewindResult ULagCompensationComponent::ServerSideRewind(ALumine* HitCharacter, const FVector_NetQuantize& TraceStart,
                                                 const FVector_NetQuantize& HitLocation, float HitTime)
{
	FFramePackage FrameToCheck = GetFrameToCheck(HitCharacter, HitTime);
	
	return ConfirmHit(FrameToCheck, HitCharacter, TraceStart, HitLocation);
}

void ULagCompensationComponent::Server_ScoreRequest_Implementation(ALumine* HitCharacter,
	const FVector_NetQuantize& TraceStart, const FVector_NetQuantize& HitLocation, float HitTime, AWeapon* DamageCauser)
{
	// 高 Ping 关闭 LagComp：武器的 bUseServerSideRewind 由开火者 Controller 的 HighPingDelegate
	// 在服务器实时改写（高 ping -> false）。此时不采信客户端的历史命中上报，跳过 rewind。
	// 伤害由服务器权威链路兜底：HitScanWeapon::Fire 的 HasAuthority() 分支用当前位置直接结算。
	if (!IsValid(DamageCauser) || !DamageCauser->bUseServerSideRewind) return;

	FServerSideRewindResult ConfirmRewindResult = ServerSideRewind(HitCharacter, TraceStart, HitLocation, HitTime);
	
	FHitResult FireHit; 
	if (ConfirmRewindResult.BHitConfirmed)
	{
		// Apply the LagCompensation on the HitScan Weapons.
		if (AHitScanWeapon* HitScanWeapon = Cast<AHitScanWeapon>(DamageCauser))
		{
			// rewind 已按头部盒子单独 Trace 得出 bHeadShot，直接据此乘爆头倍率。
			const float FinalDamage = ConfirmRewindResult.bHeadShot
				? HitScanWeapon->Damage * HitScanWeapon->GetHeadshotMultiplier()
				: HitScanWeapon->Damage;
			UGameplayStatics::ApplyPointDamage(HitCharacter, FinalDamage,  HitLocation, FireHit, Character->Controller, HitScanWeapon, HitScanWeapon->DamageTypeClass);
		}
		
		
	}
	
}

FServerSideRewindResult ULagCompensationComponent::ConfirmHit_Shotgun(const FFramePackage& Package,
	ALumine* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector& TraceEnd)
{
	if (!IsValid(HitCharacter)) return FServerSideRewindResult();

	// 缓存当前所有盒子的位置/旋转/尺寸，rewind到历史帧，测完再原样还原。
	FFramePackage CurrentFramePackage;
	CacheBoxProperties(HitCharacter, CurrentFramePackage);
	MoveBoxes(HitCharacter, Package);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::NoCollision);

	FHitResult ConfirmHitResult;
	UWorld* World = GetWorld();

	// 先只开头部盒子判定爆头。
	if (UBoxComponent* HeadBox = HitCharacter->HitCollisionBoxes[FName("head")]; IsValid(HeadBox))
	{
		HeadBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		HeadBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
	if (IsValid(World))
	{
		World->LineTraceSingleByChannel(ConfirmHitResult, TraceStart, TraceEnd, ECC_Visibility);
	}
	if (ConfirmHitResult.bBlockingHit)
	{
		ResetBoxes(HitCharacter, CurrentFramePackage);
		EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
		return FServerSideRewindResult{ .BHitConfirmed = true, .bHeadShot = true };
	}

	// 头部未中，再开所有盒子判定身体命中。
	for (auto& HitBoxEntry : HitCharacter->HitCollisionBoxes)
	{
		if (!IsValid(HitBoxEntry.Value)) continue;
		HitBoxEntry.Value->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		HitBoxEntry.Value->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
	if (IsValid(World))
	{
		World->LineTraceSingleByChannel(ConfirmHitResult, TraceStart, TraceEnd, ECC_Visibility);
	}
	if (ConfirmHitResult.bBlockingHit)
	{
		ResetBoxes(HitCharacter, CurrentFramePackage);
		EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
		return FServerSideRewindResult{ .BHitConfirmed = true, .bHeadShot = false };
	}

	// 未命中。
	ResetBoxes(HitCharacter, CurrentFramePackage);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
	return FServerSideRewindResult{ .BHitConfirmed = false, .bHeadShot = false };
}

FServerSideRewindResult ULagCompensationComponent::ShotgunServerSideRewind(ALumine* HitCharacter,
	const FVector_NetQuantize& TraceStart, const FVector& TraceEnd, float HitTime)
{
	FFramePackage FrameToCheck = GetFrameToCheck(HitCharacter, HitTime);
	return ConfirmHit_Shotgun(FrameToCheck, HitCharacter, TraceStart, TraceEnd);
}

void ULagCompensationComponent::Server_ShotgunScoreRequest_Implementation(
	const TArray<FShotgunPelletHitInfo>& PelletHitInfos, float HitTime, AShotgun* DamageCauser)
{
	if (!IsValid(DamageCauser) || !DamageCauser->bUseServerSideRewind) return;

	FShotgunServerSideRewindResult RewindResult;

	// 每颗弹丸按客户端上报的历史命中信息，在服务器对目标角色做 rewind 验证。
	for (const FShotgunPelletHitInfo& PelletInfo : PelletHitInfos)
	{
		ALumine* HitCharacter = PelletInfo.HitCharacter;
		if (!IsValid(HitCharacter)) continue;
		ULagCompensationComponent* TargetLagComp = HitCharacter->GetLagCompensationComponent();
		if (!IsValid(TargetLagComp)) continue;

		const FVector TraceEnd = PelletInfo.TraceStart + (PelletInfo.HitLocation - PelletInfo.TraceStart) * 1.25f;
		const FServerSideRewindResult Result = TargetLagComp->ShotgunServerSideRewind(
			HitCharacter, PelletInfo.TraceStart, TraceEnd, HitTime);

		if (!Result.BHitConfirmed) continue;
		if (Result.bHeadShot)
		{
			RewindResult.HeadShots.FindOrAdd(HitCharacter) += 1;
		}
		else
		{
			RewindResult.BodyShots.FindOrAdd(HitCharacter) += 1;
		}
	}

	// Instigator 用开火者（本组件 Owner）的 Controller，伤害来源为武器。
	AController* InstigatorController = IsValid(Character) ? Character->Controller : nullptr;
	if (!IsValid(InstigatorController)) return;

	const float PelletDamage = DamageCauser->GetDamage();
	const float HeadshotMult = DamageCauser->GetHeadshotMultiplier();
	const TSubclassOf<UDamageType> DamageTypeClass = DamageCauser->GetDamageTypeClass();

	// 按角色汇总：命中几颗就结算几颗的伤害，一发霰弹可对多人各自结算。
	// 头部弹丸额外乘爆头倍率（rewind 已按头部盒子单独 Trace，HeadShots 里的都是确认爆头的弹丸）。
	for (auto& HeadPair : RewindResult.HeadShots)
	{
		ALumine* Victim = HeadPair.Key;
		if (!IsValid(Victim)) continue;
		const float TotalDamage = PelletDamage * HeadshotMult * static_cast<float>(HeadPair.Value);
		UGameplayStatics::ApplyPointDamage(Victim, TotalDamage, FVector::ZeroVector, FHitResult(),
			InstigatorController, DamageCauser, DamageTypeClass);
	}
	for (auto& BodyPair : RewindResult.BodyShots)
	{
		ALumine* Victim = BodyPair.Key;
		if (!IsValid(Victim)) continue;
		const float TotalDamage = PelletDamage * static_cast<float>(BodyPair.Value);
		UGameplayStatics::ApplyPointDamage(Victim, TotalDamage, FVector::ZeroVector, FHitResult(),
			InstigatorController, DamageCauser, DamageTypeClass);
	}
}


void ULagCompensationComponent::ShowFramePackage(const FFramePackage& Package, FColor Color)
{
	for (auto& BoxEntry : Package.HitBoxInfo)
	{
		DrawDebugBox(GetWorld(), BoxEntry.Value.Location, BoxEntry.Value.BoxExtent, FQuat(BoxEntry.Value.Rotation), Color, false, 4.f);
	}
}
