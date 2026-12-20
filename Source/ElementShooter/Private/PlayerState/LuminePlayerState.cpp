
#include "PlayerState/LuminePlayerState.h"

#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Character/Lumine.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Net/UnrealNetwork.h"
#include "PlayerController/LuminePlayerController.h"

void ALuminePlayerState::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME(ALuminePlayerState, Kills);
	DOREPLIFETIME(ALuminePlayerState, Deaths);
	DOREPLIFETIME(ALuminePlayerState, Team);
}

void ALuminePlayerState::OnRep_Score()
{
	// Never gonna call on the SERVER.
	Super::OnRep_Score();
	
	ALumine* Character = Cast<ALumine>(GetPawn());
	if (!IsValid(Character)) return;
	
	ALuminePlayerController* Controller = Cast<ALuminePlayerController>(Character->GetController());
	if (!IsValid(Controller)) return;
	
	Controller->SetHUDScore(GetScore());
	
}

void ALuminePlayerState::AddToScore(float Scr)
{
	float NewScore = GetScore() + Scr;
	SetScore(NewScore);
	
	ALumine* Character = Cast<ALumine>(GetPawn());
	if (!IsValid(Character)) return;
	
	ALuminePlayerController* Controller = Cast<ALuminePlayerController>(Character->GetController());
	if (!IsValid(Controller)) return;
	
	Controller->SetHUDScore(GetScore());
}

void ALuminePlayerState::AddKill()
{
	Kills += 1;
}

void ALuminePlayerState::AddDeath()
{
	Deaths += 1;
}

FString ALuminePlayerState::GetPlayerSteamName()
{
	FString PlayerName = GetPlayerName();

	// Online::GetSubsystem 在无在线子系统时返回 nullptr，必须先判空。
	if (IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GetWorld()))
	{
		const IOnlineIdentityPtr Identity = OnlineSubsystem->GetIdentityInterface();
		if (Identity.IsValid())
		{
			const FString SteamPlayerName = Identity->GetPlayerNickname(*GetUniqueId());
			if (!SteamPlayerName.IsEmpty())
			{
				PlayerName = SteamPlayerName;
			}
		}
	}
	return PlayerName;
}

void ALuminePlayerState::SetTeam(ETeam TeamToSet)
{
	Team = TeamToSet;
	
	ALumine* Lumine = Cast<ALumine>(GetPawn());
	if (IsValid(Lumine))
	{
		Lumine->SetTeamColor(Team);
	}

	// 服务器（含 Listen Server 主机）分队后刷一次头顶名字显隐；事件驱动，非每帧。
	ALuminePlayerController::RefreshOverheadWidgetsOnLocalController(GetWorld());
}


void ALuminePlayerState::OnRep_Team()
{
	ALumine* Lumine = Cast<ALumine>(GetPawn());
	if (IsValid(Lumine))
	{
		Lumine->SetTeamColor(Team);
	}

	// 客户端收到队伍复制后刷一次头顶名字显隐。
	ALuminePlayerController::RefreshOverheadWidgetsOnLocalController(GetWorld());
}
