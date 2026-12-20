
#pragma once

#include "CoreMinimal.h"
#include "LumineMatchState.h"
#include "GameFramework/GameMode.h"
#include "PlayerState/Team.h"
#include "LumineGameMode.generated.h"

class ABombPlanter;
class ALuminePlayerState;
class ALumine;
class ALuminePlayerController;

UCLASS()
class ELEMENTSHOOTER_API ALumineGameMode : public AGameMode
{
	GENERATED_BODY()
public:
	ALumineGameMode();
	virtual void Tick(float DeltaSeconds) override;
	virtual void PlayerEliminated(ALumine* EliminatedCharacter, ALuminePlayerController* VictimController, ALuminePlayerController* AttackerController);
	virtual void RequestRespawn(ACharacter* EliminatedCharacter, AController* EliminatedController);
	// 玩家掉线/断开连接时由引擎调用：按"离开比赛"语义把他 Eliminate。
	virtual void Logout(AController* Exiting) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	// SeamlessTravel 时引擎会销毁旧 PC、生成新 PC，且不会走 OnPostLogin。
	// 新 PC 上 MatchState/LumineMatchState/StateEndTime 都是初始值，必须在 swap 完成后
	// 主动把权威状态下发一次，否则客户端停在 BeforeMatch（HUD 不显示、WarmUp 不锁移动）。
	virtual void HandleSeamlessTravelPlayer(AController*& C) override;

	// 把当前权威状态强制推给单个 Controller（Server RPC / travel 钩子共用）。
	// 走 Client RPC 传参，绕开"属性复制只在值变化时触发 OnRep"的去重，确保晚就绪的客户端也能收到。
	void ForceSyncStateToController(ALuminePlayerController* LuminePlayer);
	

	void SetLumineMatchState(ELumineMatchState NewState);
	
	void OnBombPlanted();
	void OnBombDefused();
	void OnTeamEliminated(ETeam EliminatedTeam);
	void GetPlayerStartTag(AController* EliminatedController, FString& PlayerStartName);
	void ClearAllDroppedWeapon();
	void GiveTeamBonus(ETeam InTeam, int32 InBonus);

	// 玩家中途离开比赛（主动退出 或 掉线）的统一服务器入口。
	// 与 PlayerEliminated（被击杀）分流：这里传 bPlayerLeftMatch=true，只播淘汰表现、不结算击杀。
	void PlayerLeftMatch(AController* ExitingController);
	
	// Bomb Management Related.
	bool TryStartPlanting(ABombPlanter* Planter);
	void NotifyPlantFinished(ABombPlanter* Planter);
	void AbortPlanting(ABombPlanter* Planter);

	bool TryStartDefusing(ABombPlanter* Planter);
	void NotifyDefuseFinished(ABombPlanter* Planter, const ALumine* DefusePlayer);
	void AbortDefusing(ABombPlanter* Planter);

	void ResetAllBombPlanters();

	/** 回合结束（引爆/拆除/团灭）：中断所有正在安放/拆除的玩家，清其 FX/HUD/状态。服务器权威。 */
	void InterruptAllBombActions();

	/** 服务器向所有客户端（含监听服务器主机）播报比赛公告。 */
	void BroadcastMatchAnnouncement(const FString& Text);
	
	void RecordRoundResult(ETeam WinningTeam);
	void CheckIsContinuousLosing(ETeam LosingTeam); 

	FORCEINLINE ABombPlanter* GetPlantedPlanter() const { return PlantedPlanter; }
	
	FORCEINLINE ELumineMatchState GetCurrentLumineMatchState() const { return CurrentState; }
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	float WarmUpTime = 15.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	float MatchTime = 120.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	float BombTime = 40.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	float CoolDownTime = 5.f;

	// 整场胜利阈值：任一队伍先达到该分数即获胜，进入 CoolDown 后整场结束。
	UPROPERTY(EditDefaultsOnly, Category="Match")
	int32 WinScoreThreshold = 5;
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	int32 EliminationBonus = 200;
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	// ALL PLAYERS Awarded.
	int32 WinSingleMatchBonus = 300;
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	int32 LoseSingleMatchBonus = 150;
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	int32 DefuseBombBonus = 200;
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	// ALL PLAYERS Awarded.
	int32 PlantBombBonus = 300;
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	int32 LosingStreakThreshold = 3;
	
	UPROPERTY(EditDefaultsOnly, Category="Match")
	// ALL PLAYERS Awarded.
	int32 LosingStreakBonus = 600;
	
	// 变量计数。
	int32 RedLosingStreak = 0;
	int32 BlueLosingStreak = 0;
	bool bRoundResultRecorded = false;
	
	float LevelStartingTime = 0.f;

protected:

	virtual void BeginPlay() override;
	virtual void OnMatchStateSet() override;
	virtual void HandleMatchHasStarted() override;
	
	
	// 后连接的玩家会错过 StartMatch 那一次状态下发，必须在这里补齐，
	// 否则它的 Controller 状态全是初始值（HUD 不显示、输入不锁、倒计时错乱）。
	virtual void OnPostLogin(AController* NewPlayer) override;
	
	void AssignTeam();
	void RepositionPlayers();

	// 给单个 PlayerState 分配队伍（幂等：已有队伍则直接返回当前队伍）。
	// 首次开局 spawn / SeamlessTravel 进图时，选点可能早于 AssignTeam 与 OnPostLogin，
	// 因此需要能在选点当场兜底分配。返回分配到的队伍。
	ETeam AssignTeamToPlayerState(ALuminePlayerState* LuminePlayerState);

private:

	// 时长表：获取每个阶段应该持续多少秒。
	float GetDurationForState(ELumineMatchState State) const;

	// 转移表：当前阶段超时后应该切到哪个阶段。
	ELumineMatchState GetNextState() const;

	// 给"此刻已连入"的所有 Controller 同步一次完整状态。
	void SyncAllControllers();

	// 把 GameMode 当前状态同步给指定的 Controller（含后连入的玩家）。
	// 所有下发场景统一走这里。
	void SyncStateToController(ALuminePlayerController* LuminePlayer);

	// 检查是否有队伍先到达 WinScoreThreshold：有则播报最终胜利 + 置 bMatchOver。
	// 由所有"加分 -> 进入 CoolDown"的路径统一调用（挂在 SetLumineMatchState 的 CoolDown 分支）。
	void CheckMatchVictory();

	// 整场结束：主机销毁 Session，所有客户端回主菜单。CoolDown 结束后调用。
	void EndMatchAndReturnToMenu();

	ELumineMatchState CurrentState = ELumineMatchState::ELMS_BeforeMatch;

	// 当前阶段的结束时间戳（服务器绝对时间）。
	float StateEndTime = 0.f;

	// 是否已有队伍先达标（整场结束）；置位后 CoolDown 结束不再进入下一回合。
	bool bMatchOver = false;

	// 防止 EndMatchAndReturnToMenu 被重复触发（Session 销毁是异步的）。
	bool bMatchEnding = false;

	UPROPERTY()
	ABombPlanter* PlantedPlanter;
};
