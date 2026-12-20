
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameState.h"
#include "PlayerState/Team.h"
#include "LumineGameState.generated.h"


class ALuminePlayerState;

UCLASS()
class ELEMENTSHOOTER_API ALumineGameState : public AGameState
{
	GENERATED_BODY()
	
public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	
	void NotifyScoreboardChanged();
	
	// 返回真实队伍 Map 的引用：击杀时要把死者的存活标记写回 GameState，
	// 若按值返回副本，下一次判定读到的还是旧状态，团灭永远判不出来。
	TMap<ALuminePlayerState*, bool>& GetTeamMap(ETeam InTeam);
	
	bool CheckTeamElimination(const TMap<ALuminePlayerState*, bool>& InTeam);
	
	void AddRedTeamScore();
	void AddBlueTeamScore();
	
	UFUNCTION()
	void OnRep_ScoreboardVersion();
	
	UFUNCTION()
	void OnRep_RedTeamScore();
	
	UFUNCTION()
	void OnRep_BlueTeamScore();
	
	UPROPERTY(ReplicatedUsing=OnRep_ScoreboardVersion)
	uint32 ScoreboardVersion = 0;
	
	// Use the TMap, bool is for bIsAlive.
	UPROPERTY()
	TMap<ALuminePlayerState*, bool> RedTeam;
	
	UPROPERTY()
	TMap<ALuminePlayerState*, bool> BlueTeam;
	
	UPROPERTY()
	TMap<ALuminePlayerState*, bool> EmptyTeamMap;
	
	UPROPERTY(ReplicatedUsing=OnRep_RedTeamScore)
	uint8 RedTeamScore = 0;
	
	UPROPERTY(ReplicatedUsing=OnRep_BlueTeamScore)
	uint8 BlueTeamScore = 0;
};
