
#include "GameState/LumineGameState.h"

#include "HUD/LumineHUD.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "PlayerController/LuminePlayerController.h"

void ALumineGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME(ALumineGameState, ScoreboardVersion);
	DOREPLIFETIME(ALumineGameState, RedTeamScore);
	DOREPLIFETIME(ALumineGameState, BlueTeamScore);
}

void ALumineGameState::NotifyScoreboardChanged()
{
	// Use to trigger all clients to run the OnRep function.
	++ScoreboardVersion;
	OnRep_ScoreboardVersion();
}

TMap<ALuminePlayerState*, bool>& ALumineGameState::GetTeamMap(ETeam InTeam)
{
	switch (InTeam)
	{
	case ETeam::ET_BlueTeam:
		return BlueTeam;
	case ETeam::ET_RedTeam:
		return RedTeam;
	default:
		// 兜底：无队伍时返回一个空 Map 的引用，保证调用方写回不会崩。
		return EmptyTeamMap;
	}
}

bool ALumineGameState::CheckTeamElimination(const TMap<ALuminePlayerState*, bool>& InTeam)
{
	// Called when a player get eliminated.
	// 空队伍不算团灭（否则无人队伍会误判为团灭，白送一分）。
	if (InTeam.Num() == 0) return false;

	constexpr bool IsAliveFlag = true;
	for (const auto& Player : InTeam)
	{
		if (Player.Value == IsAliveFlag)
		{
			return false;
		}
	}
	return true;
}

void ALumineGameState::AddRedTeamScore()
{
	++RedTeamScore;
	ALuminePlayerController* PlayerController = Cast<ALuminePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	if (!IsValid(PlayerController)) return;
	
	PlayerController->SetHUDRedTeam(RedTeamScore);
}

void ALumineGameState::AddBlueTeamScore()
{
	++BlueTeamScore;
	ALuminePlayerController* PlayerController = Cast<ALuminePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	if (!IsValid(PlayerController)) return;
	
	PlayerController->SetHUDBlueTeam(BlueTeamScore);
}

void ALumineGameState::OnRep_ScoreboardVersion()
{
	// Get the local player controller.
	ALuminePlayerController* PlayerController = Cast<ALuminePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	if (!IsValid(PlayerController)) return;
	
	ALumineHUD* LumineHUD = Cast<ALumineHUD>(PlayerController->GetHUD());
	if (IsValid(LumineHUD))
	{
		LumineHUD->RefreshScoreboard();
	}
}

void ALumineGameState::OnRep_RedTeamScore()
{
	ALuminePlayerController* PlayerController = Cast<ALuminePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	if (!IsValid(PlayerController)) return;
	
	PlayerController->SetHUDRedTeam(RedTeamScore);
}

void ALumineGameState::OnRep_BlueTeamScore()
{
	ALuminePlayerController* PlayerController = Cast<ALuminePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	if (!IsValid(PlayerController)) return;
	
	PlayerController->SetHUDBlueTeam(BlueTeamScore);
}
