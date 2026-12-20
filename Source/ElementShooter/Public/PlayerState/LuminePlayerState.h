
#pragma once

#include "CoreMinimal.h"
#include "Team.h"
#include "GameFramework/PlayerState.h"
#include "LuminePlayerState.generated.h"


enum class ETeam : uint8;
class ALuminePlayerController;
class ALumine;

UCLASS()
class ELEMENTSHOOTER_API ALuminePlayerState : public APlayerState
{
	GENERATED_BODY()
	
public:
	
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRep_Score() override;
	
	void AddToScore(float Scr);
	void AddKill();
	void AddDeath();
	void SetTeam(ETeam TeamToSet);
	FString GetPlayerSteamName();
	
	UFUNCTION()
	void OnRep_Team();
	
	
	UPROPERTY(Replicated)
	uint32 Deaths = 0;
	
	UPROPERTY(Replicated)
	uint32 Kills = 0;
	
	UPROPERTY(ReplicatedUsing=OnRep_Team)
	ETeam Team =ETeam::ET_NoTeam;
private:

	
};


