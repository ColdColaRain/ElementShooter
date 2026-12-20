// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Menu.generated.h"

class UMultiplayerSessionsSubsystem;
class UButton;
/**
 * 
 */
UCLASS()
class MULTIPLAYERSESSIONS_API UMenu : public UUserWidget
{
	GENERATED_BODY()
	
public:
	
	UFUNCTION(BlueprintCallable)
	void MenuSetup(int32 NumPublicConnections, FString MatchType, FString LobbyPath);

	
protected:
	
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	
	// Callbacks for the custom delegates on the MultiplayerSessionsSubsystem
	UFUNCTION()
	void OnCreateSession(bool bWasSuccessful);
	
	void OnFindSessions(const TArray<FOnlineSessionSearchResult>& SessionResult, bool bWasSuccessful);
	void OnJoinSessions(EOnJoinSessionCompleteResult::Type Result);
	
	UFUNCTION()
	void OnDestroySession(bool bWasSuccessful);
	
	UFUNCTION()
	void OnStartSession(bool bWasSuccessful);
	
private:
	
	UPROPERTY(meta = (BindWidget))
	UButton* Host_Button;
	
	UPROPERTY(meta = (BindWidget))
	UButton* Join_Button;
	
	UPROPERTY(meta = (BindWidget))
	UButton* QuitGame_Button;
	
	UFUNCTION()
	void HostButtonClicked();
	
	UFUNCTION()
	void JoinButtonClicked();
	
	UFUNCTION()
	void QuitGameButtonClicked();
	
	void MenuTearDown();
	
	// The subsystem designed to handle all online session functionality
	UPROPERTY()
	TObjectPtr<UMultiplayerSessionsSubsystem> MultiplayerSessionsSubsystem; 
	
	int32 NumberOfPublicConnections = 4;
	FString TypeOfMatch = TEXT("FreeForAll");
	FString PathToLobby = TEXT("/Game/ThirdPerson/Maps/Lobby?listen");
	
};