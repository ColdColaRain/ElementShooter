// Fill out your copyright notice in the Description page of Project Settings.


#include "MultiplayerSessionsSubsystem.h"

#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Online/OnlineSessionNames.h"

UMultiplayerSessionsSubsystem::UMultiplayerSessionsSubsystem() :
		CreateSessionCompleteDelegate(FOnCreateSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnCreateSessionComplete)),
		FindSessionsCompleteDelegate(FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::OnFindSessionsComplete)),
		JoinSessionCompleteDelegate(FOnJoinSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnJoinSessionComplete)),
		DestroySessionCompleteDelegate(FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::OnDestroySessionComplete)),
		StartSessionCompleteDelegate(FOnStartSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnStartSessionComplete))
{
	IOnlineSessionPtr SessionInterface = GetSessionInterface();
	
}

IOnlineSessionPtr UMultiplayerSessionsSubsystem::GetSessionInterface()
{
	IOnlineSubsystem* Subsystem = Online::GetSubsystem(GetWorld());
	if (!Subsystem) return nullptr;

	IOnlineSessionPtr SessionInterface = Subsystem->GetSessionInterface();
	return SessionInterface;
}

void UMultiplayerSessionsSubsystem::CreateSession(int32 NumPublicConnections, FString MatchType)
{
	if (!GetSessionInterface().IsValid()) return;
	
	auto ExistingSession = GetSessionInterface()->GetNamedSession(NAME_GameSession);
	
	if (ExistingSession != nullptr)
	{
		bCreateSessionOnDestroy = true;
		LastNumPublicConnections = NumPublicConnections;
		LastMatchType = MatchType;
		DestroySession();
	}
	
	// Add the delegate to delegate list, after the registration ->
	// This will return a delegate handle so we can use the handle to remove the delegate later
	CreateSessionCompleteDelegateHandle = GetSessionInterface()->AddOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegate);
	
	LastSessionSettings = MakeShareable(new FOnlineSessionSettings());
	LastSessionSettings->bIsLANMatch = Online::GetSubsystem(GetWorld())->GetSubsystemName() == "NULL";
	LastSessionSettings->NumPublicConnections = NumPublicConnections;
	LastSessionSettings->bAllowJoinInProgress = true;
	LastSessionSettings->bAllowJoinViaPresence = true;
	LastSessionSettings->bShouldAdvertise = true;
	LastSessionSettings->bUsesPresence =  true;
	LastSessionSettings->bUseLobbiesIfAvailable = true; // New Added
	LastSessionSettings->Set(FName("MatchType"), FString("FreeForAll"), EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	LastSessionSettings->BuildUniqueId = 1;
	
	const ULocalPlayer* LocalPlayer = GetGameInstance()->GetFirstLocalPlayerController()->GetLocalPlayer();
	const bool bIsCreateSessionSuccessful = GetSessionInterface()->CreateSession(*LocalPlayer->GetPreferredUniqueNetId(), NAME_GameSession, *LastSessionSettings);
	if (!bIsCreateSessionSuccessful)
	{
		// Clear the delegate handle
		GetSessionInterface()->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);
		
		// Broadcast our own custom delegate, this time is the false boolean
		MultiplayerOnCreateSessionComplete.Broadcast(false);
	}
	
}

void UMultiplayerSessionsSubsystem::FindSessions(int32 MaxSearchResult)
{
	// 快速连点会注册多个相同委托，先清掉旧句柄，避免完成后回调重复触发
	if (FindSessionsCompleteDelegateHandle.IsValid())
	{
		GetSessionInterface()->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
	}
	FindSessionsCompleteDelegateHandle = GetSessionInterface()->AddOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegate);
	
	LastSessionSearch = MakeShareable(new FOnlineSessionSearch());
	LastSessionSearch->MaxSearchResults = MaxSearchResult;
	LastSessionSearch->bIsLanQuery = Online::GetSubsystem(GetWorld())->GetSubsystemName() == "NULL";

	// 关键：UE5.5 的 Steam OSS 里，不设置 SEARCH_LOBBIES 时 FindSessions 走的是"服务器浏览器"
	// （SteamMatchmakingServers，会列出 AppId 480 的全球公网服务器，全是 incompatible build），
	// 只有 QuerySettings 里 SEARCH_LOBBIES=true（或已废弃的 SEARCH_PRESENCE=true）才会走 Lobby 搜索。
	LastSessionSearch->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);

	// AppId 480 是全球共享的测试 AppId，不加过滤会搜到其它开发者的游戏 Lobby（keys 不匹配，无法解析）。
	// Host 端 CreateSession 已用 ViaOnlineServiceAndPing 把 MatchType 写进 Lobby 数据，
	// 这里转成 Steam 服务端的 AddRequestLobbyListStringFilter("MatchType","FreeForAll",Equal)，
	// 只返回本项目创建的 Lobby。
	LastSessionSearch->QuerySettings.Set(FName("MatchType"), FString("FreeForAll"), EOnlineComparisonOp::Equals);
	
	const ULocalPlayer* LocalPlayer = GetWorld()->GetFirstLocalPlayerFromController();
	const bool bIsFindSessionsSuccessful = GetSessionInterface()->FindSessions(*LocalPlayer->GetPreferredUniqueNetId(), LastSessionSearch.ToSharedRef());
	if (!bIsFindSessionsSuccessful)
	{
		GetSessionInterface()->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
		MultiplayerOnFindSessionsComplete.Broadcast(TArray<FOnlineSessionSearchResult>(), false);
	}
	
}

void UMultiplayerSessionsSubsystem::JoinSession(const FOnlineSessionSearchResult& SessionResult)
{
	// Check the session interface ptr
	if (!GetSessionInterface().IsValid())
	{
		MultiplayerOnJoinSessionsComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
		return;
	}

	// 引擎从 Lobby 数据反解 SessionSettings 时，bUsesPresence 来自 SESSIONFLAGS（=true），
	// 而 bUseLobbiesIfAvailable 不在 flags 里保持默认 false，两者不等会让引擎 JoinSession 直接拒绝。
	// 这里在本地副本上把两者都置 true（与 Host 创建时一致），再交给引擎。
	FOnlineSessionSearchResult ResultCopy = SessionResult;
	ResultCopy.Session.SessionSettings.bUsesPresence = true;
	ResultCopy.Session.SessionSettings.bUseLobbiesIfAvailable = true;

	JoinSessionCompleteDelegateHandle = GetSessionInterface()->AddOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegate);
	const ULocalPlayer* LocalPlayer = GetWorld()->GetFirstLocalPlayerFromController();
	const bool bIsJoinSessionSuccessful = GetSessionInterface()->JoinSession(*LocalPlayer->GetPreferredUniqueNetId(), NAME_GameSession, ResultCopy);
	if (!bIsJoinSessionSuccessful)
	{
		GetSessionInterface()->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);
		MultiplayerOnJoinSessionsComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
	}
}

void UMultiplayerSessionsSubsystem::DestroySession()
{
	if (!GetSessionInterface().IsValid())
	{
		MultiplayerOnDestroySessionComplete.Broadcast(false);
		return;
	}
	
	DestroySessionCompleteDelegateHandle = GetSessionInterface()->AddOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegate);
	const bool bIsDestroySessionSuccessful = GetSessionInterface()->DestroySession(NAME_GameSession);
	if (!bIsDestroySessionSuccessful)
	{
		GetSessionInterface()->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
		MultiplayerOnDestroySessionComplete.Broadcast(false);
	}
}

void UMultiplayerSessionsSubsystem::StartSession()
{
}

void UMultiplayerSessionsSubsystem::OnCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
	// 1. Remove the delegate from the online session interface delegate list
	GetSessionInterface()->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);
	
	// 2. Broadcast our own custom delegate
	MultiplayerOnCreateSessionComplete.Broadcast(bWasSuccessful);
}

void UMultiplayerSessionsSubsystem::OnFindSessionsComplete(bool bWasSuccessful)
{
	GetSessionInterface()->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);

	UE_LOG(LogTemp, Warning, TEXT("Subsystem OnFindSessionsComplete: %d results (bWasSuccessful=%d)"),
		LastSessionSearch.IsValid() ? LastSessionSearch->SearchResults.Num() : 0, bWasSuccessful);

	if (LastSessionSearch->SearchResults.Num() <= 0)
	{
		MultiplayerOnFindSessionsComplete.Broadcast(TArray<FOnlineSessionSearchResult>(), false);
		return;
	}
	
	MultiplayerOnFindSessionsComplete.Broadcast(LastSessionSearch->SearchResults, bWasSuccessful);
}

void UMultiplayerSessionsSubsystem::OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	GetSessionInterface()->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);
	
	MultiplayerOnJoinSessionsComplete.Broadcast(Result);
}

void UMultiplayerSessionsSubsystem::OnDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
	GetSessionInterface()->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
	
	if (bWasSuccessful && bCreateSessionOnDestroy)
	{
		 bCreateSessionOnDestroy = false;
		CreateSession(LastNumPublicConnections, LastMatchType);
	}
	
	MultiplayerOnDestroySessionComplete.Broadcast(bWasSuccessful);
}

void UMultiplayerSessionsSubsystem::OnStartSessionComplete(FName SessionName, bool bWasSuccessful)
{
}
