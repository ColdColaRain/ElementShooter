// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LagCompensationComponent.generated.h"

class AWeapon;
class AShotgun;
class ALuminePlayerController;
class ALumine;

USTRUCT()
struct FBoxInformation
{
	GENERATED_BODY()
	
public:
	
	UPROPERTY()
	FVector Location;
	
	UPROPERTY()
	FRotator Rotation;
	
	UPROPERTY()
	FVector BoxExtent;
};


USTRUCT()
struct FFramePackage
{
	GENERATED_BODY()
public:
	
	UPROPERTY()
	float Time;
	
	UPROPERTY()
	TMap<FName, FBoxInformation> HitBoxInfo;
};

USTRUCT(BlueprintType)
struct FServerSideRewindResult
{
	GENERATED_BODY()
	
public:
	
	UPROPERTY()
	bool BHitConfirmed = false;
	
	UPROPERTY()
	bool bHeadShot = false;
};

/** 单颗霰弹的命中信息，由开火客户端上报给服务器做 rewind 验证。 */
USTRUCT(BlueprintType)
struct FShotgunPelletHitInfo
{
	GENERATED_BODY()

public:

	/** 本地预测命中的角色，未命中角色时为 nullptr（上报端会过滤掉）。 */
	UPROPERTY()
	ALumine* HitCharacter = nullptr;

	/** 射线起点（枪口），服务器 rewind 后从此处朝历史命中点 Trace。 */
	UPROPERTY()
	FVector_NetQuantize TraceStart = FVector::ZeroVector;

	/** 客户端看到的历史命中点。 */
	UPROPERTY()
	FVector_NetQuantize HitLocation = FVector::ZeroVector;
};

/** 一发霰弹经 rewind 验证后，按角色累计的头部 / 身体命中数。 */
USTRUCT(BlueprintType)
struct FShotgunServerSideRewindResult
{
	GENERATED_BODY()

public:

	UPROPERTY()
	TMap<ALumine*, int32> HeadShots;

	UPROPERTY()
	TMap<ALumine*, int32> BodyShots;
};

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class ELEMENTSHOOTER_API ULagCompensationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	friend ALumine;
	
	ULagCompensationComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;
	
	void ShowFramePackage(const FFramePackage& Package, FColor Color);
	FServerSideRewindResult ServerSideRewind(ALumine* HitCharacter, const FVector_NetQuantize& TraceStart,  const FVector_NetQuantize& HitLocation, float HitTime);
	
	UFUNCTION(Server, Reliable)
	void Server_ScoreRequest(ALumine* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize& HitLocation, float HitTime, AWeapon* DamageCauser);

	/** 霰弹枪计分请求：开火客户端上报每颗弹丸的历史命中信息，服务器逐颗 rewind 验证后按角色结算。 */
	UFUNCTION(Server, Reliable)
	void Server_ShotgunScoreRequest(const TArray<FShotgunPelletHitInfo>& PelletHitInfos, float HitTime, AShotgun* DamageCauser);

	/** 霰弹枪 rewind 验证结果：先只头部 Trace，未中再开全部盒子 Trace，返回头/身命中判定。 */
	FServerSideRewindResult ConfirmHit_Shotgun(const FFramePackage& Package, ALumine* HitCharacter,
		const FVector_NetQuantize& TraceStart, const FVector& TraceEnd);

	/** 霰弹枪服务器回退：取命中时刻帧包后调用 ConfirmHit_Shotgun。 */
	FServerSideRewindResult ShotgunServerSideRewind(ALumine* HitCharacter, const FVector_NetQuantize& TraceStart,
		const FVector& TraceEnd, float HitTime);

	
protected:

	void SaveFramePackage(FFramePackage& Package);
	FFramePackage InterpBetweenFrames(const FFramePackage& OlderFramePackage, const FFramePackage& YoungerFramePackage, float HitTime);
	FServerSideRewindResult ConfirmHit(const FFramePackage& Package, ALumine* HitCharacter, 
		const FVector_NetQuantize& TraceStart, const FVector_NetQuantize HitLocation);
	void CacheBoxProperties(ALumine* HitCharacter, FFramePackage& OutFramePackage);
	void MoveBoxes(ALumine* HitCharacter, const FFramePackage& Package);
	void ResetBoxes(ALumine* HitCharacter, const FFramePackage& Package);
	void EnableCharacterMeshCollision(ALumine* HitCharacter, ECollisionEnabled::Type CollisionEnabled);
	void HandleFramePackage();
	
	FFramePackage GetFrameToCheck(ALumine* HitCharacter, float HitTime);

private:
	
	UPROPERTY()
	ALumine* Character;
	
	UPROPERTY()
	ALuminePlayerController* LumineController;
	
	TDoubleLinkedList<FFramePackage> FrameHistory;
	
	UPROPERTY(EditAnywhere)
	float MaxRecordTime = 4.f;
};
