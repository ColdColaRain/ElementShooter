
#include "PlayerController/LuminePlayerController.h"

#include "Character/Lumine.h"
#include "Component/EconomyManagementComponent.h"
#include "HUD/LumineHUD.h"
#include "HUD/CharacterOverlay.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/Image.h" 
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameMode.h"
#include "GameMode/LumineGameMode.h"
#include "GameFramework/PlayerState.h"
#include "GameState/LumineGameState.h"
#include "PlayerState/LuminePlayerState.h"
#include "Weapon/Weapon.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

ALuminePlayerController::ALuminePlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ALuminePlayerController::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME(ALuminePlayerController, MatchState);
	DOREPLIFETIME(ALuminePlayerController, LumineMatchState);
	DOREPLIFETIME(ALuminePlayerController, StateEndTime);
}

void ALuminePlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 兜底：SeamlessTravel 进图可能让 OnRep_MatchState 早于 HUD/Pawn 就绪而错过。
	// MatchState 之后保持 InProgress、不再有复制边沿，故每帧幂等重试一次补建
	// （内部靠 bInitializedCharacterOverlay + AddCharacterOverlay 防重复，成功一次后即空转）。
	TryInitializeMatchHUD();

	// Visual Effects
	VisualHUDHealth = FMath::FInterpTo(VisualHUDHealth, HUDHealth, DeltaSeconds, 5.f);
	const float HealthPercentVisual = VisualHUDHealth/HUDMaxHealth;
	if (bIsHUDValid())
	{
		LumineHUD->CharacterOverlay->HealthBar->SetPercent(HealthPercentVisual);
	}

	SetHUDTime();

	// 炸弹安放/拆除进度条：纯本地表现，未激活时函数内部直接返回。
	UpdateHUDBombDealing(DeltaSeconds);

	// 观战条：目标血量/弹药会变化，每帧把最新值刷到自己的 Overlay。
	UpdateSpectateHUD();

	TimeSyncRunningTime += DeltaSeconds;
	if (IsLocalController() && TimeSyncRunningTime > TimeSyncFrequency)
	{
		// 每过去一段时间，就同步获取Server权威时间
		Server_RequestServerTime(GetWorld()->GetTimeSeconds());
		TimeSyncRunningTime = 0.f;
	}
	
	// Checking the player's ping.
	CheckPingRunningTime += DeltaSeconds;
	if (CheckPingRunningTime > CheckPingFrequency)
	{
		// 进图/换 Pawn 瞬间 PlayerState 可能尚未就绪（SeamlessTravel 后新 PC 的 PS 还没复制过来，
		// 或阵亡重生换 Pawn 的间隙），此时 GetPlayerState 返回 null。
		// 不判空直接 GetPingInMilliseconds() 会读 0x300 崩溃（打包版日志已实证）。
		APlayerState* LocalPlayerState = GetPlayerState<APlayerState>();
		if (IsValid(LocalPlayerState))
		{
			Current_Ping = LocalPlayerState->GetPingInMilliseconds();
			if (Current_Ping > HighPingThreshold)
			{
				Server_ReportPingStatus(true);
			}
			else
			{
				Server_ReportPingStatus(false);
			}
			SetHUDPing(Current_Ping);
		}
		// 无论 PS 是否就绪都重置计时器：未就绪时下一轮再试，不会卡死也不会崩。
		CheckPingRunningTime = 0.f;
	}
}

void ALuminePlayerController::ReceivedPlayer()
{
	// Sync with server clock as soon as possible.
	Super::ReceivedPlayer();
	if (IsLocalController())
	{
		Server_RequestServerTime(GetWorld()->GetTimeSeconds());
	}
	
}


bool ALuminePlayerController::bIsHUDValid()
{
	LumineHUD = LumineHUD == nullptr? Cast<ALumineHUD>(GetHUD()) : LumineHUD;
	bool bIsHUDValid = IsValid(LumineHUD) && IsValid(LumineHUD->CharacterOverlay);
	return bIsHUDValid;
}

void ALuminePlayerController::SetHUDHealth(float Health, float MaxHealth)
{
	// 先无条件记下权威数值：overlay 还没建好时（WarmUp 开局 / 重生 / 换图），
	// 等 TryInitializeMatchHUD 建完 overlay 后能立刻用最后一次记录把血条补上，
	// 不会出现"HUD 出来了但血量一直是默认值，直到挨打才刷新"。
	HUDHealth = Health;
	HUDMaxHealth = MaxHealth;

	if (bIsHUDValid() && IsValid(LumineHUD->CharacterOverlay->HealthBar) && IsValid(LumineHUD->CharacterOverlay->HealthText))
	{
		// UE_LOG(LogTemp, Warning, TEXT("SET HUD CALLED"));
		// Accurate value
		FString HealthText = FString::Printf(TEXT("%d/%d"), FMath::CeilToInt(Health), FMath::CeilToInt(MaxHealth));
		LumineHUD->CharacterOverlay->HealthText->SetText(FText::FromString(HealthText));
		LumineHUD->CharacterOverlay->HealthBar->SetPercent(MaxHealth > 0.f ? Health / MaxHealth : 0.f);
	}
}

void ALuminePlayerController::SetHUDScore(float Score)
{
	if (bIsHUDValid() && IsValid(LumineHUD->CharacterOverlay->ScoreAmountText))
	{
		FString Text = FString::Printf(TEXT("%d"), FMath::FloorToInt(Score));
		LumineHUD->CharacterOverlay->ScoreAmountText->SetText(FText::FromString(Text));
	}
}

void ALuminePlayerController::SetElementIcon(EElementDamageType ElementType)
{
	if (!IsValid(LumineHUD) || !IsValid(LumineHUD->CharacterOverlay)) return;
	
	// UE_LOG(LogTemp, Warning, TEXT(" ElementType :  %d "), ElementType)
	UTexture2D* TargetTexture = nullptr;
	switch (ElementType)
	{
	case EElementDamageType::EEDT_FIRE:
		LumineHUD->CharacterOverlay->ElementImage->SetOpacity(1.f);
		TargetTexture = LumineHUD->CharacterOverlay->FireIcon;
		break;
	case EElementDamageType::EEDT_ELECTRIC:
		LumineHUD->CharacterOverlay->ElementImage->SetOpacity(1.f);
		TargetTexture = LumineHUD->CharacterOverlay->ElectricIcon;
		break;
	case EElementDamageType::EEDT_ICE:
		LumineHUD->CharacterOverlay->ElementImage->SetOpacity(1.f);
		TargetTexture = LumineHUD->CharacterOverlay->IceIcon;
		break;
	case EElementDamageType::EEDT_WATER:
		LumineHUD->CharacterOverlay->ElementImage->SetOpacity(1.f);
		TargetTexture = LumineHUD->CharacterOverlay->WaterIcon;
		break;
	default:
		LumineHUD->CharacterOverlay->ElementImage->SetOpacity(0.f);
		TargetTexture = nullptr;
		break;
	}
	
	LumineHUD->CharacterOverlay->ElementImage->SetBrushFromTexture(TargetTexture);
}

void ALuminePlayerController::SetEliminationBroadcast(FString AttackerName, FString VictimName)
{
	if (!bIsHUDValid()) return;

	LumineHUD->AddKillFeedEntry(AttackerName, VictimName);
	LumineHUD->RefreshScoreboard();
}

void ALuminePlayerController::SetHitImageOpacity(float TargetOpacity, EElementDamageType ElementType)
{
	if (!bIsHUDValid()) return;
	
	FVector Color;
	switch (ElementType)
	{
		case EElementDamageType::EEDT_FIRE:
        	Color = FVector(1.0f, 0.384f, 0.239f);
        	break;
        case EElementDamageType::EEDT_ELECTRIC:
        	Color = FVector(0.439f, 0.f, 0.89f);
        	break;
        case EElementDamageType::EEDT_ICE:
			Color = FVector(0.129f, 0.776f, 0.816f);
	        break;
        case EElementDamageType::EEDT_WATER:
			Color = FVector(0.0431f, 0.2471f, 0.8275f);
			break;
        default:
			Color = FVector(1.f, 1.f, 1.f);
			break;
	}
	
	LumineHUD->CharacterOverlay->SetWarningImageOpacityAndColor(TargetOpacity, Color);
}

void ALuminePlayerController::SetElementalBurstWarning(FString ReactionName)
{
	if (!bIsHUDValid()) return;

	// 警告条已内置在 CharacterOverlay 里，直接转发，不再单独创建 Widget。
	LumineHUD->CharacterOverlay->SetElementalBurstWarning(ReactionName);
}

void ALuminePlayerController::SetHUDWeaponAmmo(float Ammo)
{
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->AmmoAmountText)) return;
	
	FString AmmoAmountText = FString::Printf(TEXT("%d"), FMath::CeilToInt(Ammo));
	LumineHUD->CharacterOverlay->AmmoAmountText->SetText(FText::FromString(AmmoAmountText));
}

void ALuminePlayerController::SetHUDWeaponInfo(FString WeaponName)
{
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->WeaponInfoText)) return;
	
	FString WeaponInfoText = FString::Printf(TEXT("[%s]"), *WeaponName);
	LumineHUD->CharacterOverlay->WeaponInfoText->SetText(FText::FromString(WeaponInfoText));
}

void ALuminePlayerController::SetHUDWeaponTotalAmmo(int32 TotalAmmo)
{
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->TotalAmmoAmountText)) return;
	
	FString TotalAmmoAmountText = FString::Printf(TEXT("%d"), TotalAmmo);
	LumineHUD->CharacterOverlay->TotalAmmoAmountText->SetText(FText::FromString(TotalAmmoAmountText));
}

void ALuminePlayerController::SetHUDWpnOpacity(float Opacity)
{
	if (!bIsHUDValid()) return;
	
	LumineHUD->CharacterOverlay->SetWeaponHUDOpacity(Opacity);
	LumineHUD->bAllowDrawCrosshair = Opacity != 0.f;
}

void ALuminePlayerController::SetSniperScope(bool bZoomIn)
{
	// 开镜序列是独立的常驻 Widget，不依赖 CharacterOverlay，所以只确认 HUD 本身有效。
	LumineHUD = IsValid(LumineHUD) ? LumineHUD : Cast<ALumineHUD>(GetHUD());
	if (!IsValid(LumineHUD)) return;

	LumineHUD->SetSniperScope(bZoomIn);
	LumineHUD->bAllowDrawCrosshair = !bZoomIn;
}

void ALuminePlayerController::ResetSniperScope()
{
	LumineHUD = IsValid(LumineHUD) ? LumineHUD : Cast<ALumineHUD>(GetHUD());
	if (!IsValid(LumineHUD)) return;

	LumineHUD->ResetSniperScope();
}

void ALuminePlayerController::SetHUDMatchCountdown(float CountdownTime)
{
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->CountdownText)) return;
	
	int32 Minutes = FMath::FloorToInt(CountdownTime / 60.f);
	int32 Seconds = CountdownTime - Minutes * 60;
	
	FString CountdownText = FString::Printf(TEXT("%d:%02d"), Minutes, Seconds);
	LumineHUD->CharacterOverlay->CountdownText->SetText(FText::FromString(CountdownText));
}

void ALuminePlayerController::SetHUDTime()
{
	// TODO: switch(LumineState) 分别处理比如引爆倒计时标红。
	
	
	float CountdownValue = 0.f;
	if (LumineMatchState != ELumineMatchState::ELMS_BeforeMatch && StateEndTime > 0.f)
	{
		CountdownValue = StateEndTime - GetServerTime();
	}

	CountdownValue = FMath::Max(0.f, CountdownValue);
	uint32 RemainingTime = FMath::CeilToInt(CountdownValue);
	if (CountdownInt != RemainingTime)
	{
		SetHUDMatchCountdown(CountdownValue);
	}
	CountdownInt = RemainingTime;
}

void ALuminePlayerController::ToggleScoreboard()
{
	// KD 板只在非 WarmUp 阶段允许打开（WarmUp 要专心买枪，防打架分心）。
	if (IsInWarmUp()) return;

	LumineHUD = IsValid(LumineHUD) ? LumineHUD : Cast<ALumineHUD>(GetHUD());
	if (IsValid(LumineHUD))
	{
		LumineHUD->ToggleScoreboard();
	}
}

void ALuminePlayerController::TogglePurchaseBoard()
{
	// 购买板只在 WarmUp 阶段允许打开。
	if (!IsInWarmUp()) return;

	LumineHUD = IsValid(LumineHUD) ? LumineHUD : Cast<ALumineHUD>(GetHUD());
	if (IsValid(LumineHUD))
	{
		LumineHUD->TogglePurchaseBoard();
	}
}

void ALuminePlayerController::ToggleSettingsMenu()
{
	LumineHUD = IsValid(LumineHUD) ? LumineHUD : Cast<ALumineHUD>(GetHUD());
	if (IsValid(LumineHUD))
	{
		LumineHUD->ToggleSettingsMenu();
	}
}

void ALuminePlayerController::RefreshUIMouseMode()
{
	// 只有需要鼠标交互的面板才显示光标（KD 记分板只读，不显示光标、也不锁游戏输入）。
	// 当前：购买板 + 设置菜单。与 Character::bIsInputLocked 保持同一判定源，
	// 避免"锁了输入却没光标 / 有光标却没锁输入"。
	const bool bPanelOpen = IsInteractivePanelOpen();

	if (bPanelOpen)
	{
		// 面板打开：显示光标并切到 GameAndUI，否则光标会被视口捕获、点不到按钮/拖不动滑块。
		SetShowMouseCursor(true);
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		// 关键：把键盘/鼠标焦点显式交给当前面板 Widget。GameAndUI 默认焦点仍在游戏视口，
		// 点击可能先被视口当成游戏输入吃掉（视角转动），按钮/滑块收不到首次点击。
		LumineHUD = IsValid(LumineHUD) ? LumineHUD : Cast<ALumineHUD>(GetHUD());
		if (IsValid(LumineHUD))
		{
			if (UUserWidget* PanelWidget = LumineHUD->GetOpenPanelWidget())
			{
				InputMode.SetWidgetToFocus(PanelWidget->TakeWidget());
			}
		}
		SetInputMode(InputMode);
	}
	else
	{
		// 面板关闭：恢复 GameOnly + 隐藏光标，Move/Drop/Equip 等输入不再被锁。
		SetShowMouseCursor(false);
		SetInputMode(FInputModeGameOnly());
	}
}

bool ALuminePlayerController::IsPurchaseBoardOpen() const
{
	const ALumineHUD* HUD = IsValid(LumineHUD) ? LumineHUD : Cast<ALumineHUD>(GetHUD());
	return IsValid(HUD) && HUD->IsPurchaseBoardOpen();
}

bool ALuminePlayerController::IsSettingsMenuOpen() const
{
	const ALumineHUD* HUD = IsValid(LumineHUD) ? LumineHUD : Cast<ALumineHUD>(GetHUD());
	return IsValid(HUD) && HUD->IsSettingsMenuOpen();
}

bool ALuminePlayerController::IsInteractivePanelOpen() const
{
	return IsPurchaseBoardOpen() || IsSettingsMenuOpen();
}

void ALuminePlayerController::SetHUDCurrentValue(int32 InValue)
{
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->CurrentValueText)) return;

	const FString ValueText = FString::Printf(TEXT("$%d"), InValue);
	LumineHUD->CharacterOverlay->CurrentValueText->SetText(FText::FromString(ValueText));

	// 购买板的资金文本与按钮可用性必须和常驻 HUD 同源同步刷新。
	// 资金变更（击杀/拆弹/团队奖励、购买扣款）最终都汇聚到这里，
	// 此前只更新常驻文本，导致"HUD 已加钱但购买板仍按旧值判断能否购买"的不同步。
	LumineHUD->RefreshPurchaseBoard();
}

void ALuminePlayerController::SetHUDPing(float Ping)
{
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->PingText)) return;
	
	FString PingText = FString::Printf(TEXT("%.0fms"), FMath::FloorToFloat(Ping));
	LumineHUD->CharacterOverlay->PingText->SetText(FText::FromString(PingText));
}

void ALuminePlayerController::SetHUDRedTeam(uint8 InRedTeamScore)
{
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->RedTeamScoreText)) return;
	
	FString RedTeamText = FString::Printf(TEXT("%d"), InRedTeamScore);
	LumineHUD->CharacterOverlay->RedTeamScoreText->SetText(FText::FromString(RedTeamText));
}

void ALuminePlayerController::SetHUDBlueTeam(uint8 InBlueTeamScore)
{
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->BlueTeamScoreText)) return;
	
	FString BlueTeamText = FString::Printf(TEXT("%d"), InBlueTeamScore);
	LumineHUD->CharacterOverlay->BlueTeamScoreText->SetText(FText::FromString(BlueTeamText));
}

void ALuminePlayerController::ClearHUDBombDealing()
{
	bBombDealingActive = false;
	BombDealingLerpPercent = 0.f;

	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->BombDealingText) || !IsValid(LumineHUD->CharacterOverlay->BombDealingBar)) return;

	LumineHUD->CharacterOverlay->BombDealingText->SetVisibility(ESlateVisibility::Hidden);
	LumineHUD->CharacterOverlay->BombDealingBar->SetVisibility(ESlateVisibility::Hidden);
	LumineHUD->CharacterOverlay->BombDealingBar->SetPercent(0.f);
}

void ALuminePlayerController::SetHUDBombDealing(const FString& Text, float InDuration)
{
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->BombDealingText) || !IsValid(LumineHUD->CharacterOverlay->BombDealingBar)) return;

	LumineHUD->CharacterOverlay->BombDealingText->SetVisibility(ESlateVisibility::Visible);
	LumineHUD->CharacterOverlay->BombDealingText->SetText(FText::FromString(Text));

	LumineHUD->CharacterOverlay->BombDealingBar->SetVisibility(ESlateVisibility::Visible);

	// 进度是纯本地表现：用本地世界时间 + 固定时长推算 0→1。
	// 权威何时结束由 CombatComponent 的 Timer / CombatState 复制决定，不依赖这里的本地时钟。
	const float Now = GetWorld()->GetTimeSeconds();
	BombDealingStartTime = Now;
	BombDealingEndTime = Now + FMath::Max(InDuration, KINDA_SMALL_NUMBER);
	BombDealingLerpPercent = 0.f;
	LumineHUD->CharacterOverlay->BombDealingBar->SetPercent(0.f);
	bBombDealingActive = true;
}

void ALuminePlayerController::UpdateHUDBombDealing(float DeltaTime)
{
	if (!bBombDealingActive) return;
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay->BombDealingBar)) return;

	// 目标百分比按本地时钟线性推进（0→1），再用 FInterpTo 平滑，避免跳变。
	const float Now = GetWorld()->GetTimeSeconds();
	const float Duration = FMath::Max(BombDealingEndTime - BombDealingStartTime, KINDA_SMALL_NUMBER);
	const float TargetPercent = FMath::Clamp((Now - BombDealingStartTime) / Duration, 0.f, 1.f);

	BombDealingLerpPercent = FMath::FInterpTo(BombDealingLerpPercent, TargetPercent, DeltaTime, 10.f);
	LumineHUD->CharacterOverlay->BombDealingBar->SetPercent(BombDealingLerpPercent);
}

void ALuminePlayerController::SetHUDMatchAnnouncement(const FString& Text)
{
	if (!bIsHUDValid() || !IsValid(LumineHUD->CharacterOverlay)) return;
	LumineHUD->CharacterOverlay->SetMatchAnnouncement(Text);
}

void ALuminePlayerController::Client_ShowMatchAnnouncement_Implementation(const FString& Text)
{
	SetHUDMatchAnnouncement(Text);
}

void ALuminePlayerController::InitializeTeamScoreHUD()
{
	UWorld* World = GetWorld();
	if (!IsValid(World)) return;

	ALumineGameState* LumineGameState = World->GetGameState<ALumineGameState>();
	if (!IsValid(LumineGameState)) return;

	SetHUDRedTeam(LumineGameState->RedTeamScore);
	SetHUDBlueTeam(LumineGameState->BlueTeamScore);
}

void ALuminePlayerController::InitializeEconomyHUD()
{
	// overlay 刚建好时主动拉一次自己的资金：OnRep 只在值变化时触发，开局初始/后加入会错过。
	ALumine* Lumine = Cast<ALumine>(GetPawn());
	if (!IsValid(Lumine)) return;

	UEconomyManagementComponent* EcoComp = Lumine->GetEcoManaComponent();
	if (!IsValid(EcoComp)) return;

	SetHUDCurrentValue(EcoComp->CurrentValue);
}

// 幂等的 HUD 初始化。
// 判定"该显示 HUD"的条件不再只押引擎 MatchState==InProgress：
// WarmUp 阶段 GameMode 虽然先 StartMatch() 置了 InProgress，但只要某端错过/还没收到
// 这次复制边沿（SeamlessTravel 进图时尤其容易发生），MatchState 就停在旧值，
// 而自定义阶段 LumineMatchState 已经在 WarmUp 上——此时 HUD 必须照常创建，
// 否则会出现"整个 WarmUp 没有 HUD，直到切 InMatch 才冒出来"。
// 所以：引擎 MatchState 到了 InProgress，或者自定义阶段已离开 BeforeMatch（WarmUp 起），
// 两者任一成立就建 overlay。
// SetMatchState / OnRep_MatchState（服务器/客户端复制边沿）、SetLumineState / OnRep_LumineState、
// OnPossess / AcknowledgePossession、Tick 兜底统一收敛到这里，bInitializedCharacterOverlay 去重。
void ALuminePlayerController::TryInitializeMatchHUD()
{
	// 标志 + overlay 仍在才跳过：SeamlessTravel 换图会重建 HUD 实例，
	// 旧 overlay 随之销毁，此时必须对新 HUD 重新初始化，不能被旧标志卡死。
	if (bInitializedCharacterOverlay && bIsHUDValid()) return;

	const bool bMatchStarted = (MatchState == MatchState::InProgress)
		|| (LumineMatchState != ELumineMatchState::ELMS_BeforeMatch);
	if (!bMatchStarted) return;

	LumineHUD = IsValid(LumineHUD) ? LumineHUD : Cast<ALumineHUD>(GetHUD());
	if (!IsValid(LumineHUD)) return; // HUD 尚未就绪，留待下一帧 Tick 兜底重试

	LumineHUD->AddCharacterOverlay(); // 内部已防重复创建 overlay
	// overlay 刚建好，主动同步一次血量 / 队伍比分 / 资金（初始 0 / 后加入错过的值）。
	if (ALumine* Lumine = Cast<ALumine>(GetPawn()))
	{
		Lumine->UpdateHUDHealth();

		// 武器 HUD 同样要补刷：开局补枪在 Pawn 的 BeginPlay 里发生，那时 overlay 还没建，
		// EquipWeapon 里的 UpdateWeaponHUD/SetHUDAmmo 等全被 bIsHUDValid() 判空丢弃。
		// overlay 此刻才就绪，按 EquippedWeapon 现状补一次弹药/武器名/透明度，
		// 覆盖 PIE 开局 / ServerTravel 进图 / 阵亡重生所有补枪路径。
		if (AWeapon* EquippedWeapon = Lumine->GetEquippedWeapon())
		{
			SetHUDWpnOpacity(1.f);
			EquippedWeapon->SetHUDAmmo();
			EquippedWeapon->SetHUDWpnInfo();
			EquippedWeapon->SetHUDTotalAmmo();
		}
	}
	InitializeTeamScoreHUD();
	InitializeEconomyHUD();
	bInitializedCharacterOverlay = true;
}

void ALuminePlayerController::RefreshAllOverheadWidgets()
{
	// 只在本机视角刷新：Listen Server 上服务器的远端 PC 副本也调用，但只处理本地控制器。
	if (!IsLocalController()) return;

	UWorld* World = GetWorld();
	if (!IsValid(World)) return;

	// 本机队伍就在自己的 PlayerState 上，不需要遍历世界找"被本地控制的角色"。
	const ALuminePlayerState* LocalPS = Cast<ALuminePlayerState>(PlayerState);
	const ETeam LocalTeam = IsValid(LocalPS) ? LocalPS->Team : ETeam::ET_NoTeam;

	for (TActorIterator<ALumine> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			(*It)->UpdateOverheadWidget(LocalTeam);
		}
	}
}

void ALuminePlayerController::RefreshAllOverheadWidgetsWithRetry()
{
	RefreshAllOverheadWidgets();
	// Widget 实例或队伍复制可能晚于事件到达，补一次短延时刷新。
	GetWorldTimerManager().SetTimer(
		OverheadRefreshRetryTimer, this, &ALuminePlayerController::RefreshAllOverheadWidgets,
		0.25f, false);
}

void ALuminePlayerController::RefreshOverheadWidgetsOnLocalController(UWorld* World)
{
	if (!IsValid(World)) return;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		ALuminePlayerController* PC = Cast<ALuminePlayerController>(It->Get());
		// 只找本机控制器（Listen Server 主机 / 纯客户端），远端 PC 副本跳过。
		if (IsValid(PC) && PC->IsLocalController())
		{
			PC->RefreshAllOverheadWidgetsWithRetry();
			return;
		}
	}
}

void ALuminePlayerController::SetMatchState(FName State)
{
	MatchState = State;
	TryInitializeMatchHUD();
}

void ALuminePlayerController::OnRep_MatchState()
{
	// 客户端收到状态复制时同样处理（OnMatchStateSet 只在服务器调用，不会复制到客户端）。
	TryInitializeMatchHUD();
}

void ALuminePlayerController::SetLumineState(ELumineMatchState NewState)
{
	LumineMatchState = NewState;
	// 阶段本身就带"比赛已开始"语义（WarmUp 起）：复制到 WarmUp 时立刻补建 HUD，
	// 不再依赖引擎 MatchState 的复制边沿。
	TryInitializeMatchHUD();
	// 服务器（含 Listen Server 主机）本地立即按新阶段收起面板。
	HandlePanelVisibilityByState();
	// 每回合开局阶段切换时刷新一次头顶名字显隐（事件驱动，非每帧）。
	RefreshAllOverheadWidgetsWithRetry();
}

void ALuminePlayerController::OnRep_LumineState()
{
	// 客户端收到状态复制后同样处理（服务器不跑自己的 OnRep，已在 SetLumineState 里做过）。
	TryInitializeMatchHUD();
	HandlePanelVisibilityByState();
	// 客户端同样在开局阶段切换时刷一次。
	RefreshAllOverheadWidgetsWithRetry();
}

void ALuminePlayerController::HandlePanelVisibilityByState()
{
	LumineHUD = IsValid(LumineHUD) ? LumineHUD : Cast<ALumineHUD>(GetHUD());
	if (!IsValid(LumineHUD)) return;

	if (IsInWarmUp())
	{
		// 进入 WarmUp：KD 板必须收起（防打架分心），购买板允许打开。
		LumineHUD->CloseScoreboard();
		// 下一回合即将 RepositionPlayers 销毁重建 Pawn：停止观战并把视角复位到自己。
		// SetLumineState（服务器）与 OnRep_LumineState（客户端）都走这里，两端一致。
		StopSpectating();
	}
	else
	{
		// 离开 WarmUp（InMatch / BombPlanted / CoolDown）：购买板必须收起。
		LumineHUD->ClosePurchaseBoard();
	}
}

void ALuminePlayerController::SetStateEndTime(float NewStateEndTime)
{
	StateEndTime = NewStateEndTime;
}

bool ALuminePlayerController::IsInWarmUp() const
{
	return LumineMatchState == ELumineMatchState::ELMS_WarmUp;
}

// ==================== 死亡观战系统 ====================

void ALuminePlayerController::RefreshSpectateCandidates(ALuminePlayerState* ExtraExcludePS)
{
	SpectateCandidates.Empty();

	// 自己的队伍：没有队伍就不观战。
	ALuminePlayerState* MyPS = GetPlayerState<ALuminePlayerState>();
	if (!IsValid(MyPS) || MyPS->Team == ETeam::ET_NoTeam) return;

	// 本地玩家自己（尸体）不能作为观战目标。
	APawn* MyPawn = GetPawn();

	// 遍历场景里所有 ALumine（含各端副本），按队伍 + 存活过滤。
	for (TActorIterator<ALumine> It(GetWorld()); It; ++It)
	{
		ALumine* LumineCharacter = *It;
		if (!IsValid(LumineCharacter) || LumineCharacter == MyPawn) continue;
		if (LumineCharacter->bEliminated()) continue;

		ALuminePlayerState* PS = LumineCharacter->GetPlayerState<ALuminePlayerState>();
		if (!IsValid(PS) || PS->Team != MyPS->Team) continue;
		// 显式排除刚死的目标：BroadcastElimination 早于 Eliminated 触发，
		// 此时目标 bIsEliminated 还没置位，靠这个参数防止把尸体当成存活候选。
		if (PS == ExtraExcludePS) continue;

		SpectateCandidates.Add(LumineCharacter);
	}

	// 目标被销毁（队友重生）后弱引用会失效，选目标前顺手清一遍。
	SpectateCandidates.RemoveAll([](const TWeakObjectPtr<ALumine>& P) { return !P.IsValid(); });
	SpectateIndex = FMath::Clamp(SpectateIndex, 0, FMath::Max(SpectateCandidates.Num() - 1, 0));
}

void ALuminePlayerController::ResolveSpectateTarget()
{
	if (SpectateCandidates.Num() == 0)
	{
		// 无存活同队者（团灭）：保持当前目标不动，即停在最后一个被击杀者的尸体上。
		return;
	}

	SpectateIndex = FMath::Clamp(SpectateIndex, 0, SpectateCandidates.Num() - 1);
	ALumine* Target = SpectateCandidates[SpectateIndex].Get();
	if (!IsValid(Target)) return;

	CurrentSpectateTarget = Target;
	// 视角平滑切换；SetViewTarget 只改相机，不改本 Controller 的 HUD/Pawn 归属。
	SetViewTarget(Target);
}

void ALuminePlayerController::StartSpectating()
{
	if (!IsLocalController()) return;

	bIsSpectating = true;
	SpectateIndex = 0;
	CurrentSpectateTarget.Reset();

	// Multicast_Eliminated 里做过 DisableInput，会让 Pawn 上所有 Enhanced Input 回调失效。
	// 观战切换 Action 也绑在这个 Pawn 上，必须重新启用输入；游戏输入靠扩展后的
	// bIsInputLocked（含 IsSpectating）门禁挡住，只有观战切换回调（不走门禁）能触发。
	if (APawn* MyPawn = GetPawn())
	{
		MyPawn->EnableInput(this);
	}

	RefreshSpectateCandidates();
	ResolveSpectateTarget();
}

void ALuminePlayerController::StopSpectating()
{
	if (!bIsSpectating) return;

	bIsSpectating = false;
	SpectateCandidates.Empty();
	SpectateIndex = 0;
	CurrentSpectateTarget.Reset();

	// 视角复位到自己（本地 Pawn）。回合重置会销毁重建 Pawn，但此时 SetViewTarget(GetPawn())
	// 若拿到的还是旧尸体也无妨——新 Pawn Possess 时引擎会重设 ViewTarget。
	if (IsValid(GetPawn()))
	{
		SetViewTarget(GetPawn());
	}

	// 隐藏观战条。
	if (bIsHUDValid())
	{
		LumineHUD->CharacterOverlay->SetSpectateInfo(FString());
	}
}

void ALuminePlayerController::CycleSpectateTarget()
{
	if (!bIsSpectating) return;

	// 候选变化时先剔除失效项，避免切到已销毁/已重生的旧 Pawn。
	SpectateCandidates.RemoveAll([](const TWeakObjectPtr<ALumine>& P)
	{
		return !P.IsValid() || P.Get()->bEliminated();
	});

	if (SpectateCandidates.Num() <= 1) return; // 0/1 人无需切换（团灭或只剩最后一人）

	// 取模循环（环形索引），用来在列表里循环往后切：到末尾之后，下一次回到第一个。
	SpectateIndex = (SpectateIndex + 1) % SpectateCandidates.Num();
	ResolveSpectateTarget();
}

void ALuminePlayerController::HandleSpectateTargetEliminated(ALuminePlayerState* VictimState)
{
	if (!bIsSpectating || !IsValid(VictimState)) return;

	// 只有"当前观战目标被击杀"才需要迁移；死的是其它人则保持当前视角。
	ALumine* Target = CurrentSpectateTarget.Get();
	if (!IsValid(Target)) return;
	ALuminePlayerState* TargetPS = Target->GetPlayerState<ALuminePlayerState>();
	if (!IsValid(TargetPS) || TargetPS != VictimState) return;

	// 迁移：重建候选（新的存活列表），再解析目标。
	// 传入 VictimState 显式排除刚死目标——BroadcastElimination 早于 Eliminated，
	// 此刻它的 bIsEliminated 尚未置位，必须靠 PS 排除，否则会被当成存活候选切回尸体。
	// 若已无存活同队者，ResolveSpectateTarget 会保持 CurrentSpectateTarget 指向刚死的这具尸体。
	RefreshSpectateCandidates(VictimState);
	ResolveSpectateTarget();
}

void ALuminePlayerController::UpdateSpectateHUD()
{
	if (!bIsSpectating || !bIsHUDValid()) return;

	ALumine* Target = CurrentSpectateTarget.Get();
	if (!IsValid(Target))
	{
		LumineHUD->CharacterOverlay->SetSpectateInfo(FString());
		return;
	}

	// 目标名字：从目标的 PlayerState 读（同队队友，客户端可读）。
	FString Name = TEXT("Unknown");
	if (ALuminePlayerState* TargetPS = Target->GetPlayerState<ALuminePlayerState>())
	{
		Name = TargetPS->GetPlayerSteamName();
	}

	const int32 HP = FMath::CeilToInt(Target->GetCurrentHealth());
	const int32 MaxHP = FMath::CeilToInt(Target->GetMaxHealth());

	// 弹药：目标的 EquippedWeapon（public 字段，复制到位）。
	int32 Ammo = 0;
	int32 TotalAmmo = 0;
	if (AWeapon* Weapon = Target->GetEquippedWeapon())
	{
		Ammo = Weapon->CurrentAmmo;
		TotalAmmo = Weapon->TotalAmmo;
	}

	const FString Info = FString::Printf(TEXT("观战中: %s    HP: %d/%d    弹药: %d/%d"),
		*Name, HP, MaxHP, Ammo, TotalAmmo);
	LumineHUD->CharacterOverlay->SetSpectateInfo(Info);
}

void ALuminePlayerController::Server_RequestServerTime_Implementation(float ClientRequestTime)
{
	float ServerTimeOfReceipt = GetWorld()->GetTimeSeconds();
	Client_ReportServerTime(ClientRequestTime, ServerTimeOfReceipt);
}

void ALuminePlayerController::Client_ReportServerTime_Implementation(float ClientRequestTime,
	float ServerReceiveRequestTime)
{
	// Calculate the roundtrip time.
	float RoundTripTime = GetWorld()->GetTimeSeconds() - ClientRequestTime; 
	SingleTripTime = RoundTripTime / 2.f;
	// Calculate the server current time.
	float CurrentServerTime = ServerReceiveRequestTime + RoundTripTime / 2.f;
	ClientServerDelta = CurrentServerTime - GetWorld()->GetTimeSeconds();
}

void ALuminePlayerController::Server_ReportPingStatus_Implementation(bool bIsHighPing)
{
	HighPingDelegate.Broadcast(bIsHighPing);
}

void ALuminePlayerController::Server_RequestMatchStateSync_Implementation()
{
	// 客户端在 possession / BeginPlay 后主动请求；服务器把自己的权威状态强制回推。
	// 走 Client RPC 带参，避免"客户端副本已是同值 -> 属性复制去重 -> OnRep 不触发"。
	if (ALumineGameMode* LumineGameMode = Cast<ALumineGameMode>(GetWorld()->GetAuthGameMode()))
	{
		LumineGameMode->ForceSyncStateToController(this);
	}
}

void ALuminePlayerController::Client_ForceMatchStateSync_Implementation(FName InMatchState,
	ELumineMatchState InLumineState, float InStateEndTime)
{
	// 只在拥有者客户端执行。用带参强制应用，绕开属性复制去重。
	// SetLumineState 内部会补建 HUD / 刷新面板 / 头顶 Widget；随后 Tick 兜底再确认一次。
	SetMatchState(InMatchState);
	SetLumineState(InLumineState);
	SetStateEndTime(InStateEndTime);
	TryInitializeMatchHUD();
}

float ALuminePlayerController::GetServerTime()
{
	if (HasAuthority())
	{
		return GetWorld()->GetTimeSeconds();
	}
	else
	{
		return GetWorld()->GetTimeSeconds() + ClientServerDelta;
	}
	
}

void ALuminePlayerController::BeginPlay()
{
	Super::BeginPlay();
	
	// Access to HUD in player controller, to change the health percent and the text.
	LumineHUD = Cast<ALumineHUD>(GetHUD());
	if (IsValid(LumineHUD))
	{
		
	}

	// SeamlessTravel / 后加入：新 PC 可能错过所有状态复制边沿，客户端主动请求一次权威状态。
	// 服务器在 AcknowledgePossession 里也会请求，这里双重保险（RPC 幂等）。
	if (IsLocalController() && !HasAuthority())
	{
		Server_RequestMatchStateSync();
	}
}

void ALuminePlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	
	if (ALumine* Char = Cast<ALumine>(InPawn))
	{
		Char->UpdateHUDHealth();
		InitializeEconomyHUD();

		// 纯客户端：ClientRestart 后走这里，绑定"离开比赛"委托，
		// 角色被 Eliminated(true) 时回到主菜单（被击杀不会广播，留场）。
		Char->OnLeftMatch.AddDynamic(this, &ALuminePlayerController::LeaveGame);
	}
	// 开局/回合重生换 Pawn：本机拿到新角色，刷一次头顶名字显隐。
	RefreshAllOverheadWidgetsWithRetry();
}

void ALuminePlayerController::AcknowledgePossession(APawn* InPawn)
{
	Super::AcknowledgePossession(InPawn);

	// 客户端侧的 Possess：回合重生会换新 Pawn，新 Pawn 的经济/血量 HUD 要在这里补一次，
	// 不能等下一次数值变化（OnRep 只在变化时触发）。
	if (InPawn != nullptr)
	{
		if (ALumine* Char = Cast<ALumine>(InPawn))
		{
			Char->UpdateHUDHealth();
		}
	}
	InitializeEconomyHUD();
	// 客户端侧回合重生换 Pawn：同样刷一次头顶名字显隐。
	RefreshAllOverheadWidgetsWithRetry();

	// 【关键】SeamlessTravel 进图后新 PC 的权威状态复制边沿已丢失，
	// 这里 possession 确认、连接已就绪，主动向服务器请求一次完整状态（HUD/输入锁/阶段）。
	// 请求是 Server RPC，服务器回推 Client RPC 强制下发，不受值变化去重影响。
	Server_RequestMatchStateSync();
}

void ALuminePlayerController::LeaveGame()
{
	if (!IsLocalController()) return;

	UWorld* World = GetWorld();
	if (!IsValid(World)) return;

	// 关键（修 UAF 崩溃）：
	// 本函数是在 ALumine::Multicast_Eliminated() -> OnLeftMatch.Broadcast() 的
	// 委托广播栈里被同步调用的。OnLeftMatch 长在 ALumine 身上，Broadcast 正在遍历它的
	// InvocationList。若此处直接 ClientReturnToMainMenuWithTextReason()，会立刻
	// HandleDisconnect 销毁当前 World，连带 ALumine 和它的 InvocationList 一起被释放；
	// 而 RPC / 委托广播栈还没回退，继续访问已释放内存 -> 非法访问(0x80000003)。
	// 因此延迟到下一帧，等广播栈完全退出后再返回主菜单。用弱 lambda 防 this 失效。
	// 
	// AI修复的。
	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			ClientReturnToMainMenuWithTextReason(FText());
		}));
}
