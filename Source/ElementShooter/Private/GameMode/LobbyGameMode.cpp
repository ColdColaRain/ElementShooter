// Fill out your copyright notice in the Description page of Project Settings.


#include "GameMode/LobbyGameMode.h"

#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"

void ALobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	
	// GameState holds a game state base, which has an array of players that have joined  the game
	
	if (!GameState) return;
	int32 NumOfPlayers = GameState.Get()->PlayerArray.Num();
	UE_LOG(LogTemp, Warning, TEXT("Players in game : %d"), NumOfPlayers);
	// Lobby 满 6 人（含 ListenServer 主机自己，即主机 + 5 个客户端）后自动开局。
	// 与 MenuSetup 的 Num Public Connections = 6 保持一致。
	if (NumOfPlayers >= 6)
	{
		UWorld* World = GetWorld();
		if (!IsValid(World)) return;
		
		bUseSeamlessTravel = true;
		World->ServerTravel(FString("/Game/Maps/TestMap?listen"));
	}
	
	APlayerState* PlayerState = NewPlayer->GetPlayerState<APlayerState>();
	if (!PlayerState) return;
	FString PlayerName = PlayerState->GetPlayerName();
	UE_LOG(LogTemp, Warning, TEXT("Players in game, Name : %s"), *PlayerName);
	
}

void ALobbyGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);
	
	if (!GameState) return;
	int32 NumOfPlayers = GameState.Get()->PlayerArray.Num();
	UE_LOG(LogTemp, Warning, TEXT("Players in game : %d"), NumOfPlayers - 1);
	
	APlayerState* PlayerState = Exiting->GetPlayerState<APlayerState>();
	if (!PlayerState) return;
	FString PlayerName = PlayerState->GetPlayerName();
	UE_LOG(LogTemp, Warning, TEXT("Players Exited : %s"), *PlayerName);
}
