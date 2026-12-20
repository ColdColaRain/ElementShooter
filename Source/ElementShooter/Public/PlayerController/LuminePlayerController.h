#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Weapon/ElementBulletType.h"
#include "GameMode/LumineMatchState.h"
#include "LuminePlayerController.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHighPingDelegate, bool, bIsHighPing);


class UCharacterOverlay;
class ALuminePlayerState;
class ALumineHUD;
class ALumine;

UCLASS()
class ELEMENTSHOOTER_API ALuminePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ALuminePlayerController();

	virtual void Tick(float DeltaSeconds) override;
	virtual void ReceivedPlayer() override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;

	bool bIsHUDValid();

	void SetHUDHealth(float Health, float MaxHealth);
	void SetHUDScore(float Score);
	void SetElementIcon(EElementDamageType ElementType);
	void SetEliminationBroadcast(FString AttackerName, FString VictimName);
	void SetHitImageOpacity(float TargetOpacity, EElementDamageType ElementType);
	void SetElementalBurstWarning(FString ReactionName);
	void SetHUDWeaponAmmo(float Ammo);
	void SetHUDWeaponInfo(FString WeaponName);
	void SetHUDWeaponTotalAmmo(int32 TotalAmmo);
	void SetHUDWpnOpacity(float Opacity);
	void SetSniperScope(bool bZoomIn);
	void ResetSniperScope();
	void SetHUDMatchCountdown(float CountdownTime);
	void SetHUDTime();
	void ToggleScoreboard();
	// 购买板只能在 WarmUp 阶段打开（防战斗中被遮挡/误操作）。
	void TogglePurchaseBoard();

	// 设置二级菜单：任意阶段可开，由 Overlay 上的设置按钮触发。
	void ToggleSettingsMenu();

	// 根据当前是否有面板打开，统一切换鼠标/输入模式：
	// 有可交互面板（购买板 / 设置菜单）→ GameAndUI + 显示光标；无 → GameOnly + 隐藏光标。
	// KD 板只读，不算进来。面板开关、状态切换强制关面板、长按鼠标松开都走这里。
	void RefreshUIMouseMode();

	// 购买板是否打开：Character 的 bIsInputLocked 用它决定是否锁住移动/丢枪/换枪等输入。
	// KD 板只读、不锁游戏输入，故这里只认购买板。
	bool IsPurchaseBoardOpen() const;

	// 是否有"需要鼠标交互且锁游戏输入"的面板打开（购买板 / 设置菜单）。
	// Character 的 bIsInputLocked 用它决定是否锁住移动/开火/丢枪/换枪等输入。
	// KD 板只读、不锁游戏输入，故这里不算它。
	bool IsInteractivePanelOpen() const;

	// 设置菜单是否打开（具体判断在 HUD）。
	bool IsSettingsMenuOpen() const;

	void SetHUDCurrentValue(int32 InValue);
	void SetHUDPing(float Ping);
	void SetHUDRedTeam(uint8 InRedTeamScore);
	void SetHUDBlueTeam(uint8 InBlueTeamScore);
	void ClearHUDBombDealing();
	// InDuration：本次操作总时长（安放/拆除不同），用来驱动进度条从 0 走到 1。
	void SetHUDBombDealing(const FString& Text, float InDuration);
	void UpdateHUDBombDealing(float DeltaTime);

	/** 本地把公告文字推给 Overlay（服务器、Listen Server 主机、客户端各自调自己的）。 */
	void SetHUDMatchAnnouncement(const FString& Text);

	/** 服务器 → 所有客户端播报比赛公告（胜负 / 下包）。监听服务器主机也会在本机执行。 */
	UFUNCTION(Client, Reliable)
	void Client_ShowMatchAnnouncement(const FString& Text);


	// overlay 创建后主动从 GameState 同步一次队伍比分：OnRep 只在值变化时触发，
	// 开局初始 0 不会触发 OnRep，且后加入客户端会错过之前的分数变化。
	void InitializeTeamScoreHUD();

	// overlay 创建后主动从自己的经济组件同步一次资金（OnRep 只在值变化时触发，开局可能错过）。
	void InitializeEconomyHUD();

	// 由 Character::OnLeftMatch 触发（只在离开者自己的客户端广播）：
	// 主动退出/掉线时返回主菜单；被击杀（bLeftMatch=false）不会触发。
	UFUNCTION()
	void LeaveGame();

	// ===== 头顶 OverheadWidget 显隐：事件驱动，非每帧 =====
	// 本机队伍直接取自己 PlayerState.Team（无需遍历世界找"本机角色"），
	// 再逐个刷新场上所有 ALumine 的头顶 Widget。只在本地控制器执行。
	// 内附一次短延时重试：Widget 实例/队伍复制可能晚于事件到达。
	void RefreshAllOverheadWidgets();
	void RefreshAllOverheadWidgetsWithRetry();

	// 分队事件（PlayerState::SetTeam / OnRep_Team）用：找到本机控制器并刷一次。
	static void RefreshOverheadWidgetsOnLocalController(UWorld* World);

	void SetMatchState(FName State);

	UFUNCTION()
	void OnRep_MatchState();

	// 幂等的 HUD 初始化：引擎 MatchState==InProgress 或自定义阶段已离开 BeforeMatch
	// （WarmUp 起）即建 overlay + 主动拉一次血量/比分/资金。
	// SetMatchState / OnRep_MatchState / SetLumineState / OnRep_LumineState /
	// OnPossess / AcknowledgePossession / Tick 兜底共用，
	// bInitializedCharacterOverlay 保证只成功执行一次。
	void TryInitializeMatchHUD();

	// 由服务器 GameMode 下发：当前游戏阶段（枚举，唯一权威状态）。
	// 复制到客户端后供 IsInWarmUp() 与倒计时阶段显示使用。
	void SetLumineState(ELumineMatchState NewState);

	// 由服务器 GameMode 下发：当前阶段的结束时间戳（服务器绝对时间）。
	// 各端用 StateEndTime - GetServerTime() 得到同步倒计时。
	void SetStateEndTime(float NewStateEndTime);

	// 供 Pawn 查询：当前是否处于 Warmup（用来禁键盘输入、保留鼠标视角）。
	// 内部读 LumineState == ELMS_WarmUp，不再依赖任何布尔标记。
	bool IsInWarmUp() const;

	// 供 Pawn 查询当前比赛阶段（复制字段，客户端可读）。
	// 炸弹交互权限（谁能安放/拆除、Widget 是否显示）据此判定。
	FORCEINLINE ELumineMatchState GetLumineMatchState() const { return LumineMatchState; }

	// ===== 死亡观战系统=====

	// 是否处于观战状态。Supply to Character::bIsInputLocked，观战时锁住游戏输入。
	FORCEINLINE bool IsSpectating() const { return bIsSpectating; }

	// 本地玩家被击杀（非主动退出）时调用：建立同队候选、选目标并 SetViewTarget。
	void StartSpectating();
	// 进入 WarmUp（回合重置会销毁重建 Pawn）时调用：清状态并把 ViewTarget 复位到自己。
	void StopSpectating();
	// 左键切换：在同队存活候选间循环；仅 1 人时保持不动。
	void CycleSpectateTarget();
	// 某个角色被淘汰时（Multicast_BroadcastElimination 调用）：若正是当前观战目标，
	// 重新解析候选并迁移到其它存活者；若已无存活者则保持当前（尸体兜底）。
	void HandleSpectateTargetEliminated(ALuminePlayerState* VictimState);
	// 每帧把观战目标的名字/血量/弹药刷到自己的 CharacterOverlay 观战条。
	void UpdateSpectateHUD();

	// Sync time between client and server.

	// Request the current server time, passing in the client's time when the request was sent.
	UFUNCTION(Server, Reliable)
	void Server_RequestServerTime(float ClientRequestTime);

	// Client RPC : Call from the server, Run on Owning Client (Only the client has the OWNERSHIP could run).
	// Reports the current server time to the client in response to Server_RequestServerTime.
	UFUNCTION(Client, Reliable)
	void Client_ReportServerTime(float ClientRequestTime, float ServerReceiveRequestTime);
	
	UFUNCTION(Server, Reliable)
	void Server_ReportPingStatus(bool bIsHighPing);

	// SeamlessTravel 后新 PC 会错过状态复制边沿（OnPostLogin 不走、首次下发早于 PC 就绪），
	// 客户端在 possession / BeginPlay 后主动请求一次，服务器回推当前权威状态。
	UFUNCTION(Server, Reliable)
	void Server_RequestMatchStateSync();

	// 服务器用 Client RPC 带参强制下发（绕开属性复制的值变化去重），
	// 客户端收到后按新状态刷新 HUD / 输入锁 / 面板 / 头顶 Widget。
	UFUNCTION(Client, Reliable)
	void Client_ForceMatchStateSync(FName InMatchState, ELumineMatchState InLumineState, float InStateEndTime);

	// Sync with server world clock.
	virtual float GetServerTime();

	virtual void AcknowledgePossession(APawn* InPawn) override; // 客户端：ClientRestart RPC 后调用
	
	FHighPingDelegate HighPingDelegate;
	
	float SingleTripTime = 0.f;

protected:
	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override; // 服务器：Possess 时调用

private:
	UPROPERTY()
	ALumineHUD* LumineHUD;

	float VisualHUDHealth = 100.f;
	float HUDHealth;
	float HUDMaxHealth;

	uint32 CountdownInt = 0;

	// Difference between the server and client time.
	float ClientServerDelta = 0.f;

	UPROPERTY(EditAnywhere)
	float TimeSyncFrequency = 5.f;

	float TimeSyncRunningTime = 0.f;

	// 引擎 MatchState 的本地副本（只负责触发 HUD 显示；WarmUp 起也会配合 LumineMatchState 建 overlay）。
	// 游戏流程不看它，全部看下面的 LumineState。
	UPROPERTY(ReplicatedUsing=OnRep_MatchState)
	FName MatchState;

	// 自定义游戏阶段（唯一权威）+ 单一结束时间戳。
	// ReplicatedUsing：状态切换时两端强制收起不符合阶段的面板（购买板/KD板）。
	UPROPERTY(ReplicatedUsing=OnRep_LumineState)
	ELumineMatchState LumineMatchState = ELumineMatchState::ELMS_BeforeMatch;

	UFUNCTION()
	void OnRep_LumineState();

	// 按当前阶段强制收起面板：非 WarmUp 收购买板，WarmUp 收 KD 板。
	// SetLumineState（服务器）与 OnRep_LumineState（客户端）都调用，保证两端一致。
	void HandlePanelVisibilityByState();

	UPROPERTY(Replicated)
	float StateEndTime = 0.f;

	UPROPERTY()
	UCharacterOverlay* CharacterOverlay;

	bool bInitializedCharacterOverlay = false;

	// 炸弹安放/拆除进度条：本地记录的起止世界时间与当前操作总时长。
	// 只在本地控制器上有意义；服务器时间由 CombatComponent 的权威 Timer 决定。
	bool bBombDealingActive = false;
	float BombDealingStartTime = 0.f;
	float BombDealingEndTime = 0.f;
	float BombDealingLerpPercent = 0.f;

	// Ping Related
	float Current_Ping = 0.f;
	float CheckPingRunningTime = 0.f;
	float CheckPingFrequency = 2.f;
	float HighPingThreshold = 100.f;

	// ===== 死亡观战状态（本地表现，不复制）=====
	bool bIsSpectating = false;
	// 观战候选：同队且未淘汰的角色。弱引用防止队友重生销毁 Pawn 后悬空。
	TArray<TWeakObjectPtr<ALumine>> SpectateCandidates;
	int32 SpectateIndex = 0;
	// 当前观战目标。弱引用，候选为空（团灭）时保持指向最后一具尸体。
	TWeakObjectPtr<ALumine> CurrentSpectateTarget;

	// 重建候选：按 Team == 自己的 Team 且 !bEliminated() 过滤。
	// ExtraExcludePS：额外排除某个 PlayerState（观战目标刚死、bIsEliminated 还没复制到位时用）。
	void RefreshSpectateCandidates(ALuminePlayerState* ExtraExcludePS = nullptr);
	// 按 SpectateIndex 选目标并 SetViewTarget；候选为空时保持当前目标不动（尸体兜底）。
	void ResolveSpectateTarget();

	// 头顶 Widget 刷新重试 Timer（只延时一次，避免和每帧刷新混淆）。
	FTimerHandle OverheadRefreshRetryTimer;
};
