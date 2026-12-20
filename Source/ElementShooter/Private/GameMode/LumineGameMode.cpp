
#include "GameMode/LumineGameMode.h"

#include "Character/Lumine.h"
#include "EngineUtils.h"
#include "Component/CombatComponent.h"
#include "Component/EconomyManagementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"
#include "GameState/LumineGameState.h"
#include "Kismet/GameplayStatics.h"
#include "PlayerController/LuminePlayerController.h"
#include "PlayerState/LuminePlayerState.h"
#include "Props/BombPlanter.h"
#include "Weapon/Weapon.h"
#include "Engine/GameInstance.h"
#include "TimerManager.h"
#include "MultiplayerSessionsSubsystem.h"

ALumineGameMode::ALumineGameMode()
{
	bDelayedStart = true;
	
}

void ALumineGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	
	if (CurrentState == ELumineMatchState::ELMS_BeforeMatch)
	{
		if (MatchState == MatchState::WaitingToStart)
		{
			StartMatch();
		}
		SetLumineMatchState(ELumineMatchState::ELMS_WarmUp);
		return;
	}

	// ============ 唯一的超时判断 ============
	// 当前阶段的时间戳到点 -> 查转移表进入下一阶段。
	if (GetWorld()->GetTimeSeconds() >= StateEndTime)
	{
		// 整场已分出胜负：CoolDown 结束不再进入下一回合，直接销毁 Session 全员回主菜单。
		if (CurrentState == ELumineMatchState::ELMS_CoolDown && bMatchOver)
		{
			EndMatchAndReturnToMenu();
			return;
		}

		// 炸弹引爆 = 攻方红队获胜：BombPlanted 阶段计时到点即结算，先加分再切状态。
		if (CurrentState == ELumineMatchState::ELMS_BombPlanted)
		{
			// 拆除时间耗尽即引爆：先中断仍在拆除/安放的玩家，去掉 DealBomb 的蒙太奇/音效/HUD，顺序重要。
			InterruptAllBombActions();
			ResetAllBombPlanters();

			if (ALumineGameState* LumineGameState = GetGameState<ALumineGameState>())
			{
				LumineGameState->AddRedTeamScore();
			}
			GiveTeamBonus(ETeam::ET_RedTeam, WinSingleMatchBonus);
			GiveTeamBonus(ETeam::ET_BlueTeam, LoseSingleMatchBonus);
			RecordRoundResult(ETeam::ET_RedTeam);
			BroadcastMatchAnnouncement(TEXT("攻方获得胜利"));
		}
		// 红队没能及时下包：守方获胜。
		if (CurrentState == ELumineMatchState::ELMS_InMatch)
		{
			InterruptAllBombActions();
			ResetAllBombPlanters();

			if (ALumineGameState* LumineGameState = GetGameState<ALumineGameState>())
			{
				LumineGameState->AddBlueTeamScore();
			}
			GiveTeamBonus(ETeam::ET_BlueTeam, WinSingleMatchBonus);
			GiveTeamBonus(ETeam::ET_RedTeam, LoseSingleMatchBonus);
			RecordRoundResult(ETeam::ET_BlueTeam);
			BroadcastMatchAnnouncement(TEXT("守方获得胜利"));
		}

		// CoolDown -> WarmUp 是"下一回合"的转移点：
		// 需要重生玩家 / 清场 / "先到 N 胜"整场结束判定的逻辑，就挂在这里。
		SetLumineMatchState(GetNextState());
		
		if (CurrentState == ELumineMatchState::ELMS_WarmUp)
		{
			RepositionPlayers();
			ClearAllDroppedWeapon();
			ResetAllBombPlanters();
		}
	}
}

void ALumineGameMode::BeginPlay()
{
	Super::BeginPlay();

	LevelStartingTime = GetWorld()->GetTimeSeconds();
}

void ALumineGameMode::OnMatchStateSet()
{
	Super::OnMatchStateSet();

	// 引擎 MatchState 是 GameMode 的字段，Controller上的同名ReplicatedUsing属性
	// 需要手动同步，客户端才会触发 OnRep_MatchState（进而显示 HUD）。
	SyncAllControllers();
}

void ALumineGameMode::HandleMatchHasStarted()
{
	Super::HandleMatchHasStarted();
	
	AssignTeam();
}

AActor* ALumineGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	FString PlayerStartTag;
	if (IsValid(Player))
	{
		GetPlayerStartTag(Player, PlayerStartTag);
	}

	// 直接按 tag 选点，不调用 FindPlayerStart(Player, Tag)：
	// 引擎的 FindPlayerStart 在找不到该 tag 的点时会回头调用 ChoosePlayerStart，
	// 在本 override 里会造成递归。这里遍历后直接随机取一个匹配点。
	if (!PlayerStartTag.IsEmpty())
	{
		TArray<AActor*> MatchingStarts;
		for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
		{
			if (It->PlayerStartTag.ToString() == PlayerStartTag)
			{
				MatchingStarts.Add(*It);
			}
		}
		if (MatchingStarts.Num() > 0)
		{
			return MatchingStarts[FMath::RandRange(0, MatchingStarts.Num() - 1)];
		}
	}

	// 没有配过该 tag 的点：退回引擎默认选点，保证一定有出生位置。
	return Super::ChoosePlayerStart_Implementation(Player);
}

void ALumineGameMode::OnPostLogin(AController* NewPlayer)
{
	Super::OnPostLogin(NewPlayer);

	// 后连接的玩家错过了 StartMatch / 各次阶段切换的广播，若不在这里补齐，
	// 它的 Controller 状态会停在初始值（HUD 不显示、输入不锁、倒计时错乱）。
	// OnPostLogin 发生在 HandleStartingNewPlayer（生成 Pawn）之前，
	// 正好赶在 Pawn 查询 IsInWarmUp() 之前把状态准备好。
	SyncStateToController(Cast<ALuminePlayerController>(NewPlayer));
	
	// 后连接的玩家也需要分配队伍。
	// 注意：从 Lobby 走 SeamlessTravel 进图时不会重新 PostLogin，
	// 这批玩家会在 ChoosePlayerStart -> GetPlayerStartTag 里当场兜底分配，
	// 所以这里只负责正常后连入的玩家；AssignTeamToPlayerState 幂等，不会重复入队。
	if (IsValid(NewPlayer))
	{
		AssignTeamToPlayerState(NewPlayer->GetPlayerState<ALuminePlayerState>());
	}
}

ETeam ALumineGameMode::AssignTeamToPlayerState(ALuminePlayerState* LuminePlayerState)
{
	if (!IsValid(LuminePlayerState)) return ETeam::ET_NoTeam;

	// 幂等：已经分过队就直接返回，避免被重复 Add 进两个 Map（团灭判定会读这些 Map）。
	if (LuminePlayerState->Team != ETeam::ET_NoTeam)
	{
		return LuminePlayerState->Team;
	}

	ALumineGameState* LumineGameState = Cast<ALumineGameState>(UGameplayStatics::GetGameState(this));
	if (!IsValid(LumineGameState)) return ETeam::ET_NoTeam;

	// 人数平衡：哪队人少进哪队；相等时进红队。
	if (LumineGameState->BlueTeam.Num() >= LumineGameState->RedTeam.Num())
	{
		LumineGameState->RedTeam.Add(LuminePlayerState, true);
		LuminePlayerState->SetTeam(ETeam::ET_RedTeam);
		return ETeam::ET_RedTeam;
	}

	LumineGameState->BlueTeam.Add(LuminePlayerState, true);
	LuminePlayerState->SetTeam(ETeam::ET_BlueTeam);
	return ETeam::ET_BlueTeam;
}

void ALumineGameMode::AssignTeam()
{
	ALumineGameState* LumineGameState = Cast<ALumineGameState>(UGameplayStatics::GetGameState(this));
	if (!IsValid(LumineGameState)) return;

	for (auto PlayerState : LumineGameState->PlayerArray)
	{
		AssignTeamToPlayerState(Cast<ALuminePlayerState>(PlayerState.Get()));
	}
}

void ALumineGameMode::RepositionPlayers()
{
	// 回合切换（CoolDown -> WarmUp，即下一回合开始）时调用。
	ALumineGameState* LumineGameState = Cast<ALumineGameState>(UGameplayStatics::GetGameState(this));
	if (!IsValid(LumineGameState)) return;

	// 1. 把上一回合团灭留下的死亡标记全部重置为存活。
	for (auto& Player : LumineGameState->BlueTeam)
	{
		Player.Value = true;
	}
	for (auto& Player : LumineGameState->RedTeam)
	{
		Player.Value = true;
	}

	// 2. 回合制：下一回合开始时把所有仍连入的玩家重生到随机 PlayerStart。
	// 走 RequestRespawn（Reset + Destroy 旧角色 + RestartPlayerAtPlayerStart）：
	// 只处理仍有 Pawn 的 Controller；已离开比赛（掉线/退出）的玩家 Logout 时已移除，自然被排除。
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AController* PlayerController = It->Get();
		if (!IsValid(PlayerController)) continue;
		ALumine* Character = Cast<ALumine>(PlayerController->GetPawn());
		if (!IsValid(Character)) continue;
		
		if (Character->bEliminated())
		{
			// Eliminated Character : Request to respawn.
			RequestRespawn(Cast<ACharacter>(PlayerController->GetPawn()), PlayerController);
		}
		else
		{
			// Still Alive Character : Just teleport.
			Character->ResetHealthForNewRound();
			FString PlayerStartName;
			GetPlayerStartTag(PlayerController, PlayerStartName);
			AActor* SpawnPoint = FindPlayerStart(PlayerController, PlayerStartName);
			Character->TeleportTo(SpawnPoint->GetActorLocation(), SpawnPoint->GetActorRotation(), false, true);
		}


	}
}

void ALumineGameMode::SetLumineMatchState(ELumineMatchState NewState)
{
	// 时间戳只在这里派生。
	CurrentState = NewState;
	
	StateEndTime = (NewState == ELumineMatchState::ELMS_BeforeMatch)? 0.f : GetWorld()->GetTimeSeconds() + GetDurationForState(NewState);

	// 一次同步到位：阶段 + 时间戳 + 引擎 MatchState。
	// 外部事件（如下包）只需调这个函数，时间戳自动跟着重算，不用手动改。
	SyncAllControllers();

	// 所有回合结算（团灭/超时/引爆/拆弹）最终都会进入 CoolDown，
	// 统一在这里检查是否有队伍率先到达 WinScoreThreshold。
	if (NewState == ELumineMatchState::ELMS_CoolDown)
	{
		CheckMatchVictory();
	}
}

float ALumineGameMode::GetDurationForState(ELumineMatchState State) const
{
	// 时长表：状态 -> 秒数。
	switch (State)
	{
	case ELumineMatchState::ELMS_WarmUp:
		return WarmUpTime;
	case ELumineMatchState::ELMS_InMatch: 
		return MatchTime;
	case ELumineMatchState::ELMS_BombPlanted:
		return BombTime;
	case ELumineMatchState::ELMS_CoolDown:
		return CoolDownTime;
	default:
		return 0.f; // BeforeMatch / ELMS_MAX 没有倒计时
	}
}

ELumineMatchState ALumineGameMode::GetNextState() const
{
	// 转移表：当前阶段超时后该去哪。
	switch (CurrentState)
	{
	case ELumineMatchState::ELMS_WarmUp:
		return ELumineMatchState::ELMS_InMatch;     // 准备结束 -> 正式比赛
	case ELumineMatchState::ELMS_InMatch:
		return ELumineMatchState::ELMS_CoolDown;    // 比赛时间耗尽
	case ELumineMatchState::ELMS_BombPlanted:
		return ELumineMatchState::ELMS_CoolDown;    // 炸弹引爆
	case ELumineMatchState::ELMS_CoolDown:
		return ELumineMatchState::ELMS_WarmUp;      // 下一回合
	default:
		return ELumineMatchState::ELMS_BeforeMatch;
	}
}

void ALumineGameMode::OnBombPlanted()
{
	if (CurrentState != ELumineMatchState::ELMS_InMatch) return;

	SetLumineMatchState(ELumineMatchState::ELMS_BombPlanted);
	BroadcastMatchAnnouncement(TEXT("服务器正在被破解"));
}

void ALumineGameMode::OnBombDefused()
{
	if (CurrentState != ELumineMatchState::ELMS_BombPlanted) return;

	// 一旦被Defuse，就代表守方蓝队获胜，加分。
	// 必须先加分再切 CoolDown：SetLumineMatchState(CoolDown) 内部会检查整场胜负。
	ALumineGameState* LumineGameState = Cast<ALumineGameState>(UGameplayStatics::GetGameState(this));
	if (!IsValid(LumineGameState)) return;

	LumineGameState->AddBlueTeamScore();
	GiveTeamBonus(ETeam::ET_BlueTeam, WinSingleMatchBonus);
	GiveTeamBonus(ETeam::ET_RedTeam, LoseSingleMatchBonus);
	RecordRoundResult(ETeam::ET_BlueTeam);
	BroadcastMatchAnnouncement(TEXT("守方获得胜利"));

	SetLumineMatchState(ELumineMatchState::ELMS_CoolDown);
}

void ALumineGameMode::PlayerLeftMatch(AController* ExitingController)
{
	// 服务器权威入口：主动退出（Server_LeaveMatch）与掉线（Logout）都汇聚到这里。
	// 只播淘汰表现、清战斗状态，不结算击杀/死亡分。
	if (!IsValid(ExitingController)) return;

	ALumine* LeavingCharacter = Cast<ALumine>(ExitingController->GetPawn());
	if (!IsValid(LeavingCharacter)) return;

	// 防重复：返回主菜单会再触发一次 Logout，已经被淘汰过就不再处理。
	if (LeavingCharacter->bEliminated()) return;

	LeavingCharacter->Eliminated(true);
	
	// 当玩家离开，需要解除Team。
	ALumineGameState* LumineGameState = Cast<ALumineGameState>(UGameplayStatics::GetGameState(this));
	if (!IsValid(LumineGameState)) return;
	
	ALuminePlayerState* LuminePlayerState = ExitingController->GetPlayerState<ALuminePlayerState>();
	if (!IsValid(LuminePlayerState)) return;
	
	if (LumineGameState->RedTeam.Contains(LuminePlayerState))
	{
		LumineGameState->RedTeam.Remove(LuminePlayerState);
	}
	if (LumineGameState->BlueTeam.Contains(LuminePlayerState))
	{
		LumineGameState->BlueTeam.Remove(LuminePlayerState);
	}
	
}

bool ALumineGameMode::TryStartPlanting(ABombPlanter* Planter)
{
	if (CurrentState != ELumineMatchState::ELMS_InMatch) return false;
	if (!IsValid(Planter)) return false;
	
	// 在地图中只要有任何一个Planter是处于非Idle状态中，就拒绝所有的安放请求。
	for (TActorIterator<ABombPlanter> It(GetWorld()); It; ++It)
	{
		if ((*It)->GetPlanterState() != EBombPlanterState::EBPS_Idle)
		{
			return false;
		}
	}
	
	Planter->SetPlanterState(EBombPlanterState::EBPS_Planting);
	return true;
}

void ALumineGameMode::NotifyPlantFinished(ABombPlanter* Planter)
{
	if (!IsValid(Planter)) return;
	
	Planter->SetPlanterState(EBombPlanterState::EBPS_Planted);
	PlantedPlanter = Planter;
	OnBombPlanted();
	
	// 只要下包，全红队都能获得奖励。
	GiveTeamBonus(ETeam::ET_RedTeam, PlantBombBonus);
}

void ALumineGameMode::AbortPlanting(ABombPlanter* Planter)
{
	if (IsValid(Planter))
	{
		Planter->SetPlanterState(EBombPlanterState::EBPS_Idle);
	}
}

bool ALumineGameMode::TryStartDefusing(ABombPlanter* Planter)
{
	if (CurrentState != ELumineMatchState::ELMS_BombPlanted) return false;
	// 只能去尝试Defuse被安放炸弹的Planter。
	if (!IsValid(Planter) || Planter != PlantedPlanter) return false;
	if (Planter->GetPlanterState() != EBombPlanterState::EBPS_Planted) return false;
	
	Planter->SetPlanterState(EBombPlanterState::EBPS_Defusing);
	return true;
}

void ALumineGameMode::NotifyDefuseFinished(ABombPlanter* Planter, const ALumine* DefusePlayer)
{
	if (!IsValid(Planter)) return;
	
	Planter->SetPlanterState(EBombPlanterState::EBPS_Idle);
	PlantedPlanter = nullptr;
	OnBombDefused();
	
	// 只有DefuseBomb的单个Player才可以获得奖励。
	if (IsValid(DefusePlayer) && IsValid(DefusePlayer->GetEcoManaComponent()))
	{
		DefusePlayer->GetEcoManaComponent()->AddValue(DefuseBombBonus);
	}
}

void ALumineGameMode::AbortDefusing(ABombPlanter* Planter)
{
	if (IsValid(Planter))
	{
		Planter->SetPlanterState(EBombPlanterState::EBPS_Planted);
	}
}

void ALumineGameMode::ResetAllBombPlanters()
{
	// 对局结束的时候，兜底要把所有的Planter都重置回原本的状态。
	PlantedPlanter = nullptr;
	for (TActorIterator<ABombPlanter> It(GetWorld()); It; ++It)
	{
		(*It)->SetPlanterState(EBombPlanterState::EBPS_Idle);
		(*It)->Multicast_StopPlantedWarningFX();
		
	}
}

void ALumineGameMode::InterruptAllBombActions()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ALumine* Character = Cast<ALumine>((*It)->GetPawn());
		if (!IsValid(Character)) continue;

		UCombatComponent* CombatComponent = Character->GetCombatComponent();
		if (!IsValid(CombatComponent)) continue;

		const ECombatState State = CombatComponent->GetCombatState();
		if (State == ECombatState::ECS_BombPlanting || State == ECombatState::ECS_BombDefusing)
		{
			CombatComponent->InterruptBombAction();
		}
	}
}

void ALumineGameMode::BroadcastMatchAnnouncement(const FString& Text)
{
	// 对每个 PlayerController 走 Client RPC：远端客户端各收各的，监听服务器主机在本机也执行。
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ALuminePlayerController* PC = Cast<ALuminePlayerController>(*It);
		if (IsValid(PC))
		{
			PC->Client_ShowMatchAnnouncement(Text);
		}
	}
}

void ALumineGameMode::RecordRoundResult(ETeam WinningTeam)
{
	// 防止出现重复结算的问题。
	if (bRoundResultRecorded) return;

	if (WinningTeam != ETeam::ET_RedTeam && WinningTeam != ETeam::ET_BlueTeam) return;
	bRoundResultRecorded = true;

	const ETeam LosingTeam = (WinningTeam == ETeam::ET_RedTeam) ? ETeam::ET_BlueTeam : ETeam::ET_RedTeam;
	// 只要赢了一局游戏，就要清理连胜的计数。
	if (WinningTeam == ETeam::ET_RedTeam)
	{
		RedLosingStreak = 0;
	}
	else
	{
		BlueLosingStreak = 0;
	}

	CheckIsContinuousLosing(LosingTeam);
}

void ALumineGameMode::CheckIsContinuousLosing(ETeam LosingTeam)
{
	// 添加连败兜底机制，当发现连败了3把，全队给予600的连败奖励。
	// Streak直接利用引用，修改对应选择的变量。
	int32& Streak = (LosingTeam == ETeam::ET_RedTeam) ? RedLosingStreak : BlueLosingStreak;
	Streak++;
	if (Streak < LosingStreakThreshold) return;
	
	Streak = 0;
	GiveTeamBonus(LosingTeam, LosingStreakBonus);
	
}

void ALumineGameMode::CheckMatchVictory()
{
	// 整场已分出胜负：不再重复播报/切换，避免覆盖 CoolDown 期间的表现。
	if (bMatchOver) return;

	ALumineGameState* LumineGameState = GetGameState<ALumineGameState>();
	if (!IsValid(LumineGameState)) return;

	ETeam Winner = ETeam::ET_NoTeam;
	if (LumineGameState->RedTeamScore >= WinScoreThreshold)
	{
		Winner = ETeam::ET_RedTeam;
	}
	else if (LumineGameState->BlueTeamScore >= WinScoreThreshold)
	{
		Winner = ETeam::ET_BlueTeam;
	}

	if (Winner == ETeam::ET_NoTeam) return;

	bMatchOver = true;

	// 通过 AnnouncementText 播报整场胜负（覆盖本回合"攻/守方获得胜利"的短公告）。
	const TCHAR* TeamName = (Winner == ETeam::ET_RedTeam) ? TEXT("攻方") : TEXT("守方");
	BroadcastMatchAnnouncement(FString::Printf(TEXT("%s率先抵达%d分，获得胜利！"), TeamName, WinScoreThreshold));
}

void ALumineGameMode::EndMatchAndReturnToMenu()
{
	if (bMatchEnding) return;
	bMatchEnding = true;

	// 延迟一帧执行：本函数由 Tick 的超时分支调用，若同步销毁 Session / 返回主菜单，
	// 会在当前 Tick 调用栈里销毁 World，导致后续逻辑访问失效对象。
	UWorld* World = GetWorld();
	if (!IsValid(World)) return;

	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (!IsValid(GetWorld())) return;

		// 遵循项目现有的回主菜单分流（见 CharacterOverlay::ExitButtonClicked）：
		//   主机（Listen Server）：销毁 Session，靠 OnDestroySession 回调里的 ReturnToMainMenuHost 回主菜单。
		//   远程客户端：走内置 RPC 返回主菜单（DestroySession 不会自动踢掉已连接的客户端）。
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			ALuminePlayerController* PC = Cast<ALuminePlayerController>(*It);
			if (!IsValid(PC)) continue;

			if (PC->HasAuthority())
			{
				if (UGameInstance* GameInstance = GetGameInstance())
				{
					if (UMultiplayerSessionsSubsystem* Sessions = GameInstance->GetSubsystem<UMultiplayerSessionsSubsystem>())
					{
						Sessions->DestroySession();
					}
				}
			}
			else
			{
				PC->ClientReturnToMainMenuWithTextReason(FText());
			}
		}
	}));
}

void ALumineGameMode::Logout(AController* Exiting)
{
	// 必须在 Super::Logout 之前处理：一旦 Super 执行，Controller 与 Pawn 解除关联、
	// PlayerState 也可能被清掉，就拿不到要淘汰的角色了。
	PlayerLeftMatch(Exiting);

	Super::Logout(Exiting);
}


void ALumineGameMode::SyncAllControllers()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		SyncStateToController(Cast<ALuminePlayerController>(*It));
	}
}

void ALumineGameMode::SyncStateToController(ALuminePlayerController* LuminePlayer)
{
	if (!IsValid(LuminePlayer)) return;
	
	LuminePlayer->SetMatchState(MatchState);
	LuminePlayer->SetLumineState(CurrentState);
	LuminePlayer->SetStateEndTime(StateEndTime);
}

void ALumineGameMode::ForceSyncStateToController(ALuminePlayerController* LuminePlayer)
{
	if (!IsValid(LuminePlayer)) return;

	// 服务器本地也设一遍（Listen Server 主机 + 让复制属性 shadow 值对齐权威值），
	// 再额外走 Client RPC 带参强制下发——因为若客户端那份恰好已是同值，单靠属性复制
	// 会被去重、OnRep 不触发，HUD/输入锁就永远补不回来。
	LuminePlayer->SetMatchState(MatchState);
	LuminePlayer->SetLumineState(CurrentState);
	LuminePlayer->SetStateEndTime(StateEndTime);
	LuminePlayer->Client_ForceMatchStateSync(MatchState, CurrentState, StateEndTime);
}

void ALumineGameMode::HandleSeamlessTravelPlayer(AController*& C)
{
	Super::HandleSeamlessTravelPlayer(C);

	// SeamlessTravel 会销毁旧 PC、Spawn 新 PC，只迁移 PlayerState，
	// 不迁移 PC 上的 MatchState/LumineMatchState/StateEndTime（新 PC 是初始值）。
	// 且此处不经过 OnPostLogin，故必须在这里补一次权威状态下发。
	ALuminePlayerController* NewPC = Cast<ALuminePlayerController>(C);
	if (!IsValid(NewPC)) return;

	ForceSyncStateToController(NewPC);
	// PlayerState 同样可能在 travel 中重置队伍，补一次幂等分配。
	AssignTeamToPlayerState(NewPC->GetPlayerState<ALuminePlayerState>());
}


void ALumineGameMode::PlayerEliminated(ALumine* EliminatedCharacter, ALuminePlayerController* VictimController,
                                       ALuminePlayerController* AttackerController)
{
	// 防重复淘汰：元素爆发的追加伤害是通过 ApplyPointDamage 发出的，会递归再进一次
	// Receive_PointDamage，导致同一次命中的内外两层都判定 CurrentHealth == 0，
	// 各自调用本函数 → 死亡播报播两遍。
	// Eliminated() 里的 Multicast_Eliminated 会把 bIsEliminated 置 true（服务器本地同步执行），
	// 所以在单一权威入口用它守卫，保证一次淘汰只结算/播报一次。
	if (!IsValid(EliminatedCharacter) || EliminatedCharacter->bEliminated()) return;

	if (!IsValid(VictimController) || !IsValid(AttackerController)) return;

	ALuminePlayerState* AttackerPlayerState = Cast<ALuminePlayerState>(AttackerController->PlayerState);
	ALuminePlayerState* VictimPlayerState = Cast<ALuminePlayerState>(VictimController->PlayerState);

	// 播报（Kill Feed）始终执行：友军伤害也会播报，但不能结算击杀收益。
	EliminatedCharacter->Multicast_BroadcastElimination(AttackerPlayerState, VictimPlayerState);

	// 友军伤害判定：攻击者与受害者属于同一有效队伍时视为友伤。
	// 只有非 NoTeam 的同队才算，避免热身/未分队阶段被误判为友伤。
	const bool bFriendlyFire =
		IsValid(AttackerPlayerState) && IsValid(VictimPlayerState) &&
		AttackerPlayerState != VictimPlayerState &&
		AttackerPlayerState->Team != ETeam::ET_NoTeam &&
		AttackerPlayerState->Team == VictimPlayerState->Team;

	if (IsValid(AttackerPlayerState) && AttackerPlayerState != VictimPlayerState && !bFriendlyFire)
	{
		// Add score via the attacker state.
		AttackerPlayerState->AddToScore(1.f);
		AttackerPlayerState->AddKill();
	}

	if (IsValid(VictimPlayerState))
	{
		VictimPlayerState->AddDeath();
	}

	if (IsValid(EliminatedCharacter))
	{
		EliminatedCharacter->Eliminated();
	}

	ALumineGameState* LumineGameState = GetGameState<ALumineGameState>();
	if (IsValid(LumineGameState))
	{
		// Update the Scoreboard in via the game state.
		LumineGameState->NotifyScoreboardChanged();
	
		if (IsValid(VictimPlayerState))
		{
			// 处理角色被击杀的情况：当角色被击杀，指定Map中的PlayerState值就要改为false（表示已经被击杀）。
			// 同时，一旦这个角色被击杀，就需要判断这个队伍是否被团灭，如果被团灭，就应该结束Match，判断胜负，进入CoolDown环节。
			ETeam Team = VictimPlayerState->Team;
			TMap<ALuminePlayerState*, bool>& TeamMap = LumineGameState->GetTeamMap(Team);
			if (TeamMap.Contains(VictimPlayerState))
			{
				TeamMap[VictimPlayerState] = false;
			}
			if (LumineGameState->CheckTeamElimination(TeamMap))
			{
				OnTeamEliminated(Team);
			}
		}
	}
	
	// 处理当角色被击杀的时候，如果她正在处理炸弹，那应该终止处理炸弹的进程。
	if (UCombatComponent* CombatComponent = EliminatedCharacter->GetCombatComponent())
	{
		const ECombatState State = CombatComponent->GetCombatState();
		if (State == ECombatState::ECS_BombPlanting || State == ECombatState::ECS_BombDefusing)
		{
			CombatComponent->InterruptBombAction();
		}
	}
	
	// 对于攻击者，要给予击杀奖励，同时给击杀者播放击杀2D音效。
	// 友伤不授予奖励、不播放击杀音效（播报仍照常显示）。
	if (!bFriendlyFire)
	{
		ALumine* AttackerCharacter = Cast<ALumine>(AttackerController->GetPawn());
		if (IsValid(AttackerCharacter))
		{
			AttackerCharacter->AttackerPlayEliminationSound();
			AttackerCharacter->GetEcoManaComponent()->AddValue(EliminationBonus);
		}
	}

}

void ALumineGameMode::OnTeamEliminated(ETeam EliminatedTeam)
{
	ALumineGameState* LumineGameState = Cast<ALumineGameState>(UGameplayStatics::GetGameState(this));
	if (!IsValid(LumineGameState)) return;
	
	if (CurrentState != ELumineMatchState::ELMS_InMatch && CurrentState != ELumineMatchState::ELMS_BombPlanted) return;
	
	// 结算分数 + 播报获胜方。
	switch (EliminatedTeam)
	{
	case ETeam::ET_BlueTeam:
		LumineGameState->AddRedTeamScore();
		GiveTeamBonus(ETeam::ET_RedTeam, WinSingleMatchBonus);
		GiveTeamBonus(ETeam::ET_BlueTeam, LoseSingleMatchBonus);
		RecordRoundResult(ETeam::ET_RedTeam);
		BroadcastMatchAnnouncement(TEXT("攻方获得胜利"));
		break;
	case ETeam::ET_RedTeam:
		if (IsValid(PlantedPlanter) && (PlantedPlanter->GetPlanterState() == EBombPlanterState::EBPS_Planted
			|| PlantedPlanter->GetPlanterState() == EBombPlanterState::EBPS_Defusing))
		{
			// 这个就保证Planter此时正处在被放置或者被拆除的状态，蓝队即使把红队全部消灭也需要按时拆除炸弹。
			// 这里是判断团灭的地方，所以如果炸弹仍在被操作状态，那么就不应该算分，直接return：因为Switch后面就是设置MatchState到CoolDown了。
			return;
		}
		LumineGameState->AddBlueTeamScore();
		GiveTeamBonus(ETeam::ET_BlueTeam, WinSingleMatchBonus);
		GiveTeamBonus(ETeam::ET_RedTeam, LoseSingleMatchBonus);
		RecordRoundResult(ETeam::ET_BlueTeam);
		BroadcastMatchAnnouncement(TEXT("守方获得胜利"));
		break;
	default:
		break;
	}
	
	SetLumineMatchState(ELumineMatchState::ELMS_CoolDown);
	
}

void ALumineGameMode::RequestRespawn(ACharacter* EliminatedCharacter, AController* EliminatedController)
{
	// 资金挂在 Pawn 的 Economy 组件上，重生会销毁旧 Pawn 建新的：
	// 不迁移的话，阵亡玩家下一回合会被重置回初始保底（400），
	// 而本回合存活的玩家保留结余 —— 出现"死一次钱就没了"的经济不同步。
	// 必须在 Destroy 之前把旧值读出来，新 Pawn 生成后再写回（与初始保底取较大值）。
	int32 PreservedMoney = 0;
	if (IsValid(EliminatedCharacter))
	{
		if (ALumine* OldLumine = Cast<ALumine>(EliminatedCharacter))
		{
			if (UEconomyManagementComponent* OldEco = OldLumine->GetEcoManaComponent())
			{
				PreservedMoney = OldEco->GetCurrentValue();
			}
		}
		EliminatedCharacter->Reset();
		EliminatedCharacter->Destroy();
	}

	FString PlayerStartName;
	GetPlayerStartTag(EliminatedController, PlayerStartName);

	if (IsValid(EliminatedController))
	{
		AActor* SpawnPoint = FindPlayerStart(EliminatedController, PlayerStartName);
		if (IsValid(SpawnPoint))
		{
			RestartPlayerAtPlayerStart(EliminatedController, SpawnPoint);

			if (PreservedMoney > 0)
			{
				if (ALumine* NewLumine = Cast<ALumine>(EliminatedController->GetPawn()))
				{
					if (UEconomyManagementComponent* NewEco = NewLumine->GetEcoManaComponent())
					{
						// 新 Pawn 的 BeginPlay 已把保底资金写入，这里取两者较大值：
						// 结余高于保底就保留结余，低于保底则按保底补足。
						NewEco->SetValue(FMath::Max(PreservedMoney, NewEco->GetCurrentValue()));
					}
				}
			}
		}
	}
}

void ALumineGameMode::GetPlayerStartTag(AController* EliminatedController, FString& PlayerStartName)
{
	PlayerStartName = FString(TEXT("NoTeamSpawnTag"));
	if (!IsValid(EliminatedController)) return;

	ALuminePlayerState* PlayerState = EliminatedController->GetPlayerState<ALuminePlayerState>();
	if (!IsValid(PlayerState)) return;

	// ===== 时序兜底（关键）=====
	// 首次开局 spawn 发生在 Super::HandleMatchHasStarted() 内部，早于本类的 AssignTeam()；
	// 且 SeamlessTravel 进图不会重新 PostLogin，OnPostLogin 的分配也不执行。
	// 因此选点这一刻 Team 往往还是 NoTeam —— 当场分配，保证拿到有效 Tag。
	// 幂等：后续 AssignTeam / OnPostLogin 再调会自动跳过，不会重复入队。
	// 直接在这里就分配Team。
	ETeam Team = AssignTeamToPlayerState(PlayerState);

	switch (Team)
	{
	case ETeam::ET_BlueTeam:
		PlayerStartName = FString(TEXT("BlueTeamSpawnTag"));
		break;
	case ETeam::ET_RedTeam:
		PlayerStartName = FString(TEXT("RedTeamSpawnTag"));
		break;
	default:
		// 仍无队伍（如拿不到 GameState），保留 NoTeamSpawnTag。
		break;
	}
}

void ALumineGameMode::ClearAllDroppedWeapon()
{
	TArray<AActor*> WeaponResult;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), AWeapon::StaticClass(), WeaponResult);
	for (auto& WeaponEntry : WeaponResult)
	{
		AWeapon* Weapon = Cast<AWeapon>(WeaponEntry);
		if (IsValid(Weapon) && Weapon->GetWeaponState() == EWeaponState::EWS_Dropped)
		{
			Weapon->Destroy();
		}
	}
}

void ALumineGameMode::GiveTeamBonus(ETeam InTeam, int32 InBonus)
{
	for (TActorIterator<ALuminePlayerState> It(GetWorld()); It; ++It)
	{
		// 获取当前世界中所有的PlayerState。
		ALuminePlayerState* LuminePlayerState = *It;
		if (LuminePlayerState->Team == InTeam)
		{
			// 给指定的Team给予指定奖励。
			ALumine* Lumine = Cast<ALumine>(LuminePlayerState->GetPawn());
			if (IsValid(Lumine))
			{
				Lumine->GetEcoManaComponent()->AddValue(InBonus);
			}
		}
	}
}
