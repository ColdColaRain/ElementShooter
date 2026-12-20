// Fill out your copyright notice in the Description page of Project Settings.


#include "Menu.h"

#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystemUtils.h"
#include "Components/Button.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/KismetSystemLibrary.h"

void UMenu::MenuSetup(int32 NumPublicConnections, FString MatchType, FString LobbyPath)
{
	// 蓝图传参为空/非法时保留头文件里的默认值（4 / FreeForAll），
	// 避免 TypeOfMatch 被清空导致 MatchType 匹配永远失败
	if (NumPublicConnections > 0)
	{
		NumberOfPublicConnections = NumPublicConnections;
	}
	if (!MatchType.IsEmpty())
	{
		TypeOfMatch = MatchType;
	}
	PathToLobby = FString::Printf(TEXT("%s?listen"), *LobbyPath);
	
	AddToViewport();
	SetVisibility(ESlateVisibility::Visible);
	SetIsFocusable(true);
	
	UWorld* World = GetWorld();
	if (World)
	{
		APlayerController* PlayerController = World->GetFirstPlayerController();
		if (PlayerController)
		{
			FInputModeUIOnly InputMode;
			InputMode.SetWidgetToFocus(TakeWidget());
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PlayerController->SetInputMode(InputMode);
			PlayerController->SetShowMouseCursor(true);
		}
	}
	
	UGameInstance* GameInstance = GetGameInstance();
	if (!IsValid(GameInstance)) return;
	
	MultiplayerSessionsSubsystem = GameInstance->GetSubsystem<UMultiplayerSessionsSubsystem>();
	
	// Bind delegate callback functions
	// 当对方BroadCast的时候，会调用这里的回调函数
	if (!IsValid(MultiplayerSessionsSubsystem)) return;
	MultiplayerSessionsSubsystem->MultiplayerOnCreateSessionComplete.AddDynamic(this, &ThisClass::OnCreateSession);
	MultiplayerSessionsSubsystem->MultiplayerOnFindSessionsComplete.AddUObject(this, &ThisClass::OnFindSessions);
	MultiplayerSessionsSubsystem->MultiplayerOnJoinSessionsComplete.AddUObject(this, &ThisClass::OnJoinSessions);
	MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.AddDynamic(this, &ThisClass::OnDestroySession);
	MultiplayerSessionsSubsystem->MultiplayerOnStartSessionComplete.AddDynamic(this, &ThisClass::OnStartSession);
	
}

void UMenu::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	
	if (!IsValid(Host_Button)) return;
	Host_Button->OnClicked.AddDynamic(this, &UMenu::HostButtonClicked);
	
	if (!IsValid(Join_Button)) return;
	Join_Button->OnClicked.AddDynamic(this, &UMenu::JoinButtonClicked);
	
	if (!IsValid(QuitGame_Button)) return;
	QuitGame_Button->OnClicked.AddDynamic(this, &UMenu::QuitGameButtonClicked);
	
}

void UMenu::NativeDestruct()
{
	// This is called when the player move to a new level
	MenuTearDown();
	
	Super::NativeDestruct();
}

void UMenu::OnCreateSession(bool bWasSuccessful)
{
	if (bWasSuccessful)
	{
		UE_LOG(LogTemp, Warning, TEXT("Call from the Menu class : Create Session Successful!"));
		
		// Teleport to the Lobby Level only when the session creation was successful
		UWorld* World = GetWorld();
		if (IsValid(World))
		{
			World->ServerTravel(PathToLobby);
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("Call from the Menu class : Create Session Failed!"))
		Host_Button->SetIsEnabled(true);
	}
	
}

void UMenu::OnFindSessions(const TArray<FOnlineSessionSearchResult>& SessionResult, bool bWasSuccessful)
{
	if (!IsValid(MultiplayerSessionsSubsystem)) return;

	UE_LOG(LogTemp, Warning, TEXT("OnFindSessions: %d results (bWasSuccessful=%d), TypeOfMatch=%s"),
		SessionResult.Num(), bWasSuccessful, *TypeOfMatch);

	// 本地玩家 UniqueId：必须过滤掉自己开的房间。
	// 未过滤时（同账号双开 / 自己先 Host 再 Find）会把自己的房间当成别人的去 Join，
	// 拿到自己的连接地址后 ClientTravel 连自己，Steam 报
	// "Cannot create P2P connection to local identity"。
	FString LocalUniqueIdString;
	if (const ULocalPlayer* OwningLocalPlayer = GetOwningLocalPlayer())
	{
		if (const TSharedPtr<const FUniqueNetId> LocalUniqueId = OwningLocalPlayer->GetPreferredUniqueNetId().GetUniqueNetId())
		{
			LocalUniqueIdString = LocalUniqueId->ToString();
		}
	}

	for (const FOnlineSessionSearchResult& Result : SessionResult)
	{
		FString SettingsValue;
		Result.Session.SessionSettings.Get(FName("MatchType"), SettingsValue);

		// OwningUserId 可能为空（部分平台/搜索结果不填），必须先判空再取字符串。
		const FString OwnerIdString = Result.Session.OwningUserId.IsValid()
			? Result.Session.OwningUserId->ToString()
			: FString(TEXT("None"));

		UE_LOG(LogTemp, Warning, TEXT("OnFindSessions: result MatchType=%s (OwnerId=%s)"),
			*SettingsValue, *OwnerIdString);

		if (!LocalUniqueIdString.IsEmpty() && OwnerIdString == LocalUniqueIdString)
		{
			UE_LOG(LogTemp, Warning, TEXT("OnFindSessions: skip own session (OwnerId=%s)"), *OwnerIdString);
			continue;
		}

		if (SettingsValue == TypeOfMatch)
		{
			MultiplayerSessionsSubsystem->JoinSession(Result);
			return;
		}
	}
	
	// 没有可加入的房间（结果为 0 / 全部 MatchType 不匹配 / 只有自己的房间）：
	// 无条件恢复按钮，否则用户会卡在"加入"按钮永远灰掉的状态。
	Join_Button->SetIsEnabled(true);
}

void UMenu::OnJoinSessions(EOnJoinSessionCompleteResult::Type Result)
{
	// 只有真正加入成功才去拿连接地址并传送
	if (Result != EOnJoinSessionCompleteResult::Success)
	{
		UE_LOG(LogTemp, Warning, TEXT("Join session failed: %d"), static_cast<int32>(Result));
		Join_Button->SetIsEnabled(true);
		return;
	}
	
	IOnlineSubsystem* Subsystem = Online::GetSubsystem(GetWorld());
	if (!Subsystem) return;
	
	IOnlineSessionPtr SessionInterface = Subsystem->GetSessionInterface();
	if (!SessionInterface.IsValid()) return;
	
	FString ConnectAddress;
	if (!SessionInterface->GetResolvedConnectString(NAME_GameSession, ConnectAddress) || ConnectAddress.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("Failed to resolve connect string for session GameSession"));
		Join_Button->SetIsEnabled(true);
		return;
	}
	
	UE_LOG(LogTemp, Warning, TEXT("Connect string : %s"), *ConnectAddress);
	
	APlayerController* PlayerController = GetGameInstance()->GetFirstLocalPlayerController();
	if (PlayerController)
	{
		PlayerController->ClientTravel(ConnectAddress, TRAVEL_Absolute);
	}
}

void UMenu::OnDestroySession(bool bWasSuccessful)
{
}

void UMenu::OnStartSession(bool bWasSuccessful)
{
}

void UMenu::HostButtonClicked()
{
	Host_Button->SetIsEnabled(false);
	
	if (!IsValid(MultiplayerSessionsSubsystem)) return;
	MultiplayerSessionsSubsystem->CreateSession(NumberOfPublicConnections, TypeOfMatch);
}

void UMenu::JoinButtonClicked()
{
	Join_Button->SetIsEnabled(false);
	
	if (!IsValid(MultiplayerSessionsSubsystem)) return;
	
	MultiplayerSessionsSubsystem->FindSessions(10000);
	
}

void UMenu::QuitGameButtonClicked()
{
	Join_Button->SetIsEnabled(false);
	
	UWorld* World = GetWorld();
	if (!IsValid(World)) return;
	APlayerController* PlayerController = World->GetFirstPlayerController();
	if (!IsValid(PlayerController)) return;
	
	UKismetSystemLibrary::QuitGame(World, PlayerController, EQuitPreference::Quit, false);	
}

void UMenu::MenuTearDown()
{
	// Remove the menu the widget
	RemoveFromParent();
	UWorld* World = GetWorld();
	if (!IsValid(World)) return;
	
	APlayerController* PlayerController = World->GetFirstPlayerController();
	if (!IsValid(PlayerController)) return;
	
	FInputModeGameOnly InputMode;
	PlayerController->SetInputMode(InputMode);
	PlayerController->SetShowMouseCursor(false);
}

