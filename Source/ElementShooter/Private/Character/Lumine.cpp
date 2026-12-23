
#include "Character/Lumine.h"

#include "ElementShooter.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "OnlineSubsystemUtils.h"
#include "Camera/CameraComponent.h"
#include "Chaos/AABBTree.h"
#include "Component/CombatComponent.h"
#include "GameInstance/LumineGameInstance.h"
#include "Component/EconomyManagementComponent.h"
#include "Component/ElementAttachComponent.h"
#include "Props/BombPlanter.h"
#include "Component/LagCompensationComponent.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "ElementShooter/ElementShooterCharacter.h"
#include "GameMode/LumineGameMode.h"
#include "HUD/OverheadWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Net/UnrealNetwork.h"
#include "PlayerController/LuminePlayerController.h"
#include "PlayerState/LuminePlayerState.h"
#include "Weapon/ElementBullet.h"
#include "Weapon/Weapon.h"

ALumine::ALumine()
{
	PrimaryActorTick.bCanEverTick = true;
	
	// 角色不随着控制器旋转，只让相机随着控制器旋转
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetMesh());
	CameraBoom->TargetArmLength = 600.f;
	CameraBoom->bUsePawnControlRotation = true; // 让相机臂随着控制器旋转
	
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
	
	GetCharacterMovement()->MaxWalkSpeed = 350.f;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 0.f, 600.f);
	
	OverheadWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("OverheadWidget"));
	OverheadWidget->SetupAttachment(GetRootComponent());
	// 头顶 Name Tag 的 WidgetClass 由 BP_LumineBase 指定为 WBP_OverheadWidget（C++ 不再代建可视树）。
	OverheadWidget->SetWidgetSpace(EWidgetSpace::Screen);
	OverheadWidget->SetDrawSize(FVector2D(320.f, 48.f));
	OverheadWidget->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
	OverheadWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Screen 空间的 WidgetComponent 以组件自身的 IsVisible() 作为 AddWidgetToScreen 的开关
	// （UUserWidget 的 SlateVisibility 在 GSlateWorldWidgetIgnoreNotVisibleWidgets=false 时不被检查）。
	// 默认隐藏兜底：即使所有分队/开局事件都早于 WBP 实例创建，敌方名字也不会默认暴露。
	OverheadWidget->SetVisibility(false, false);
	
	CombatComponent = CreateDefaultSubobject<UCombatComponent>(TEXT("Combat Component"));
	// Component are special, they don't need to register in the GetLifetimeReplicatedProps
	CombatComponent->SetIsReplicated(true);
	
	// Dedicated to handle the element reactions.
	ElementAttachComponent = CreateDefaultSubobject<UElementAttachComponent>(TEXT("Element Attach Component"));
	ElementAttachComponent->SetIsReplicated(true);
	
	LagCompensationComponent = CreateDefaultSubobject<ULagCompensationComponent>(TEXT("Lag Compensation Component"));
	LagCompensationComponent->SetIsReplicated(true);
	
	EcoManaComponent = CreateDefaultSubobject<UEconomyManagementComponent>(TEXT("Economy Management Component"));
	EcoManaComponent->SetIsReplicated(true);

	GetCharacterMovement()->NavAgentProps.bCanCrouch = true;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionObjectType(ECC_SkeletalMesh);
	GetMesh()->SetCollisionResponseToChannel( ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel( ECC_Visibility, ECR_Block);
	
	TurningInPlace = ETurningInPlace::ETIP_NotTurning;
	
	SetNetUpdateFrequency(66.f);
	SetMinNetUpdateFrequency(33.f);
	
	DissolveTimeline = CreateDefaultSubobject<UTimelineComponent>(TEXT("Dissolve Timeline Component"));
	
	// Hit Boxes Setup Attachment.
	SetUpHitBoxes();

}

void ALumine::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// 服务器把权威 ControlRotation 写入复制属性，供观战者客户端的 SpringArm 使用。
	// 只有服务器有权威 Controller，客户端写入无效，故用 HasAuthority 限定。
	if (HasAuthority() && IsValid(Controller))
	{
		ReplicatedViewRotation = Controller->GetControlRotation();
	}
	
	if (GetLocalRole() > ROLE_SimulatedProxy && IsLocallyControlled())
	{
		// Apply when only locally controlled.
		AimOffset(DeltaTime);
	}
	else
	{
		MovementReplicationRefreshTime += DeltaTime;
		if (MovementReplicationRefreshTime > 0.25f)
		{
			// Handle AO_Yaw.
			OnRep_ReplicatedMovement();
		}
		// Handle AO_Pitch.
		SetAO_Pitch();
	}
	
	HideCameraWhenClose();
	InitializeHUD();
	InitializeTeam();
	// 头顶 Widget 的名字/显隐改为事件驱动，不再每帧刷新。

	// 本地控制端每帧根据"是否站在箱子旁 + 队伍 + 阶段"同步交互提示。
	// 只给本地玩家显示，且不依赖 Overlap 事件（阶段切换时不会重触发）。
	if (IsLocallyControlled())
	{
		UpdateBombPlanterPrompt();
	}
}

void ALumine::BeginPlay()
{
	Super::BeginPlay();
	
	CurrentHealth = MaxHealth;
	UpdateHUDHealth();

	// 缓存 GameInstance，供 Look 高频读取灵敏度（拖滑块实时生效）。
	CachedGameInstance = Cast<ULumineGameInstance>(GetGameInstance());
	
	if (HasAuthority())
	{
		// Bind the delegate, called when receive point damage.
		OnTakePointDamage.AddDynamic(this, &ALumine::Receive_PointDamage);

		// 开局补枪：所有需要补枪的场景都会"新建 Pawn"，而新 Pawn 必经 BeginPlay。
		UCombatComponent* Combat = GetCombatComponent();
		if (IsValid(Combat) && !IsValid(Combat->EquippedWeapon))
		{
			Combat->SpawnWeapon(EWeaponType::EWT_Pistol);
		}
	}
	
	SetOverlayOutlineEnable(true);

	// 新 Pawn（含远端角色的客户端副本）生成后刷一次头顶名字显隐：
	// 只找本机控制器执行，避免世界遍历放到 Tick。
	ALuminePlayerController::RefreshOverheadWidgetsOnLocalController(GetWorld());
}

void ALumine::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	
	if (!IsValid(CombatComponent)) return;
	CombatComponent->Character = this;
	
	if (!IsValid(LagCompensationComponent)) return;
	LagCompensationComponent->Character = this;
	if (IsValid(LuminePlayerController))
	{
		LagCompensationComponent->LumineController = Cast<ALuminePlayerController>(Controller);
	}
	
	if (!IsValid(EcoManaComponent)) return;
	EcoManaComponent->Character = this;
}


void ALumine::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	// REGISTER the variables need to be replicated.
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME_CONDITION(ALumine, OverlappingWeapon, COND_OwnerOnly);
	
	DOREPLIFETIME(ALumine, CurrentHealth);

	// 观战用：视角旋转要对所有端可见（被观战者的相机朝向），不能用 COND_OwnerOnly。
	DOREPLIFETIME(ALumine, ReplicatedViewRotation);
}

void ALumine::UpdateHUDHealth()
{
	LuminePlayerController = LuminePlayerController == nullptr? Cast<ALuminePlayerController>(Controller) : LuminePlayerController;
	
	if (IsValid(LuminePlayerController))
	{
		// LINK : Lumine -> LuminePlayerController -> HUD -> OverlayWidget
		LuminePlayerController->SetHUDHealth(CurrentHealth, MaxHealth);
	}
}

void ALumine::Eliminated(bool bPlayerLeftMatch)
{
	 // only called on the SERVER.
	// 淘汰打断换弹：服务器权威收尾（清 CombatState + 本地停蒙太奇）。
	if (IsValid(CombatComponent))
	{
		CombatComponent->FinishReload();
	}
	
	if (IsValid(ElementAttachComponent))
	{
		ElementAttachComponent->DestroyIceCube();
	}
	
	Multicast_Eliminated(bPlayerLeftMatch);
	
	if (IsValid(CombatComponent) && IsValid(CombatComponent->EquippedWeapon))
	{
		CombatComponent->EquippedWeapon->Dropped();

		// 服务器上把 EquippedWeapon 清空，两个目的：
		// 1. 状态正确：角色死后手里不再持有枪，复活也不会引用旧枪；
		// 2. 复制到客户端后触发 OnRep_EquippedWeapon 的 null 分支，拥有者客户端由此隐藏武器 HUD（服务器不能直接替客户端改 HUD）。
		// 服务器自己不跑 OnRep，主机的 HUD 在下面手动清。
		CombatComponent->EquippedWeapon = nullptr;
		CombatComponent->UpdateWeaponHUD(0.f);
	}
}

void ALumine::LeaveMatch()
{
	if (!IsLocallyControlled()) return;

	Server_LeaveMatch();
}

void ALumine::Server_LeaveMatch_Implementation()
{

	ALumineGameMode* LumineGameMode = GetWorld()->GetAuthGameMode<ALumineGameMode>();
	if (IsValid(LumineGameMode))
	{
		LumineGameMode->PlayerLeftMatch(GetController());
	}
}

void ALumine::InitializeHUD()
{
	if (LuminePlayerState == nullptr)
	{
		LuminePlayerState = GetPlayerState<ALuminePlayerState>();
		if (IsValid(LuminePlayerState))
		{
			LuminePlayerState->AddToScore(0.f);
		}
	}
}

void ALumine::InitializeTeam()
{
	if (!IsValid(LuminePlayerState))
	{
		LuminePlayerState = GetPlayerState<ALuminePlayerState>();
	}

	// 只在队伍变化时应用，避免每帧 SetMaterial 覆盖掉溶解材质。
	if (IsValid(LuminePlayerState) && LuminePlayerState->Team != LastAppliedTeamColor)
	{
		SetTeamColor(LuminePlayerState->Team);
	}
}

void ALumine::UpdateOverheadWidget(ETeam LocalTeam)
{
	if (!IsValid(OverheadWidget)) return;

	// ===== 显隐判定：仅同队可见 =====
	// 自己的角色永远显示；别人的角色只有和本地玩家同队（且已有有效队伍）才显示，
	// 敌方（蓝队看红队 / 红队看蓝队）直接隐藏，避免隔墙透视敌方名字。
	// LocalTeam 由本机 PlayerController 传入（它自己的 PlayerState.Team 就是本机玩家队伍），
	// 不再每个角色各自遍历世界找"本机角色"。
	ALuminePlayerState* MyPS = GetPlayerState<ALuminePlayerState>();
	const bool bShouldShow = IsLocallyControlled()
		|| (IsValid(MyPS) && LocalTeam != ETeam::ET_NoTeam && MyPS->Team == LocalTeam);

	// 【关键】组件级可见性才是 Screen 空间的真正开关（IsWidgetVisible / AddWidgetToScreen 都看它），
	// 且它不依赖 WBP 实例——必须先切，不能等 GetUserWidgetObject() 成功才处理。
	// 否则 WBP 晚创建时这次刷新会提前 return，敌方 Widget 保持默认可见而暴露。
	if (bOverheadWidgetShown != bShouldShow)
	{
		bOverheadWidgetShown = bShouldShow;
		OverheadWidget->SetVisibility(bShouldShow, true);
	}

	if (!bShouldShow)
	{
		// 隐藏期间不必碰 Widget 实例，也不必刷文本。
		return;
	}

	// ===== 名字文本：依赖 WBP 实例，晚创建也不影响显隐（上面组件已按队伍切换） =====
	UOverheadWidget* Overhead = Cast<UOverheadWidget>(OverheadWidget->GetUserWidgetObject());
	if (!IsValid(Overhead)) return;

	// 显示时把 UUserWidget 自身也设为可见（World 空间需要；Screen 空间靠上面的组件开关）。
	if (Overhead->GetVisibility() != ESlateVisibility::HitTestInvisible)
	{
		Overhead->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	// 名字挂在 PlayerState 上（重生换 Pawn 也不会丢），取 Steam 昵称，失败回退引擎 PlayerName。
	if (!IsValid(MyPS)) return;

	const FString SteamName = MyPS->GetPlayerSteamName();
	if (SteamName == CachedOverheadSteamName) return;

	CachedOverheadSteamName = SteamName;
	Overhead->SetDisplayText(SteamName);
}

void ALumine::HideOverheadWidget()
{
	// 被淘汰/换回合时立刻隐藏：旧 Pawn 即将销毁，不能等下一次事件驱动刷新。
	if (IsValid(OverheadWidget))
	{
		OverheadWidget->SetVisibility(false, true);
	}
	if (UOverheadWidget* Overhead = IsValid(OverheadWidget)
		? Cast<UOverheadWidget>(OverheadWidget->GetUserWidgetObject()) : nullptr)
	{
		Overhead->SetVisibility(ESlateVisibility::Collapsed);
	}
	bOverheadWidgetShown = false;
}

void ALumine::SetOverlayOutlineEnable(bool bEnable)
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	if (!IsValid(MeshComponent)) return;
	
	if (bEnable)
	{
		MeshComponent->SetOverlayMaterial(OverlayOutlineMaterial);
	}
	else
	{
		MeshComponent->SetOverlayMaterial(nullptr);
	}
}

void ALumine::Multicast_Eliminated_Implementation(bool bPlayerLeftMatch)
{
	bIsEliminated = true;
	bLeftMatch = bPlayerLeftMatch;
	// 被击杀立即隐藏头顶名字（旧 Pawn 即将被换回合销毁，不等下一次事件刷新）。
	HideOverheadWidget();
	PlayEliminatedMontage();

	// 当被击败的时候，要查询时候正在处理炸弹，如果正在处理的话，要清掉HUD显示。
	// 已经在GameMode中实现，不需要重复处理。
	
	// 淘汰在所有机器播：各端本地直接停掉换弹蒙太奇，不必等 CombatState 复制滞后。
	StopReloadMontage();

	// 淘汰强制收起狙击镜（纯本地表现）：只有本地玩家自己的 HUD 有镜，
	// 非本地机器上无权也无需收别人的镜。
	if (IsLocallyControlled() && IsValid(LuminePlayerController))
	{
		LuminePlayerController->ResetSniperScope();
	}
	
	// 元素表现迁到组件：淘汰时每个客户端本地清（客户端发 NetMulticast 会被忽略），
	// 所以走 ClearElementLocal 而不是带 RPC 的 ClearAttachedElement。
	if (IsValid(ElementAttachComponent))
	{
		ElementAttachComponent->ClearElementLocal();
		// 爆发 Niagara 已从 ClearElementLocal 解耦，淘汰时在这里单独清，避免死亡后残留。
		ElementAttachComponent->ClearElementBurstVFX();
	}
	if (IsValid(LuminePlayerController))
	{
		LuminePlayerController->SetHUDWeaponAmmo(0.f);
	}
	
	// Start dissolve effect.
	SetOverlayOutlineEnable(false);
	if (IsValid(DissolveMaterialInstance_Slot1) && IsValid(DissolveMaterialInstance_Slot2) 
		&& IsValid(DissolveMaterialInstance_Slot3) && IsValid(DissolveMaterialInstance_Slot4))
	{
		DynamicDissolveMaterialInstance_Slot1 = UMaterialInstanceDynamic::Create(DissolveMaterialInstance_Slot1, this);
		DynamicDissolveMaterialInstance_Slot2 = UMaterialInstanceDynamic::Create(DissolveMaterialInstance_Slot2, this);
		DynamicDissolveMaterialInstance_Slot3 = UMaterialInstanceDynamic::Create(DissolveMaterialInstance_Slot3, this);
		DynamicDissolveMaterialInstance_Slot4 = UMaterialInstanceDynamic::Create(DissolveMaterialInstance_Slot4, this);
		GetMesh()->SetMaterial(0, DynamicDissolveMaterialInstance_Slot1);
		GetMesh()->SetMaterial(1, DynamicDissolveMaterialInstance_Slot2);
		GetMesh()->SetMaterial(2, DynamicDissolveMaterialInstance_Slot3);
		GetMesh()->SetMaterial(3, DynamicDissolveMaterialInstance_Slot4);
		
		DynamicDissolveMaterialInstance_Slot1->SetScalarParameterValue(TEXT("Dissolve"), 0.55f);
		DynamicDissolveMaterialInstance_Slot1->SetScalarParameterValue(TEXT("Lightness"), 200.f);
	}
	StartDissolve();
	
	// Disable movement and collision.
	GetCharacterMovement()->DisableMovement();
	GetCharacterMovement()->StopMovementImmediately();
	if (IsValid(LuminePlayerController))
	{
		DisableInput(LuminePlayerController);
	}
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 分流：只有"主动退出/掉线"（bLeftMatch=true）才让离开者本地返回主菜单。
	// Multicast 在所有端执行，用 IsLocallyControlled 限定只在"离开者自己的客户端"广播，
	// 其余端（包括被击杀的受害者端）不会触发返回。被击杀时 bLeftMatch=false，天然不走这里，
	// 角色以淘汰状态留在场上，等回合切换由 GameMode 重生。
	if (bLeftMatch && IsLocallyControlled())
	{
		OnLeftMatch.Broadcast();
	}

	// 被击杀（非主动退出）且是本地玩家：延迟 3s 再开启死亡观战。
	// 先让本体的死亡/溶解动画播完，再切视角，避免死亡瞬间硬切到队友。
	// 用独立 SpectateEnterTimer，与观战目标迁移用的 SpectateTimer 互不覆盖。
	if (!bLeftMatch && IsLocallyControlled() && IsValid(LuminePlayerController))
	{
		GetWorld()->GetTimerManager().SetTimer(
			SpectateEnterTimer, this, &ALumine::OnSpectateEnterTimerFinished, 3.f, false);
	}
}

void ALumine::OnSpectateEnterTimerFinished()
{
	// Timer 到期时再做一次门禁：回合可能已切走、玩家可能已主动退出/重生，
	// 这些情况下都不应再切入观战（避免把视角设到一个已销毁/新生的 Pawn 上）。
	if (bLeftMatch || !IsLocallyControlled() || !IsValid(LuminePlayerController)) return;

	// StartSpectating 内部会重新 EnableInput 让观战切换 Action 可用。
	LuminePlayerController->StartSpectating();
	GetWorld()->GetTimerManager().ClearTimer(SpectateEnterTimer);
}

void ALumine::PlayRandomMontageSection(UAnimMontage* Montage)
{
	if (!IsValid(Montage)) return;

	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!IsValid(AnimInstance)) return;
	
	int32 SectionCount = Montage->GetNumSections();
	if (SectionCount <= 0) return;

	// 随机取一个Section下标
	int32 RandomIdx = FMath::RandRange(0, SectionCount - 1);
	FName RandomSectionName = Montage->GetSectionName(RandomIdx);

	if (RandomSectionName == NAME_None) return;
	
	AnimInstance->Montage_Play(Montage);
	AnimInstance->Montage_JumpToSection(RandomSectionName, Montage);

}

void ALumine::SetOverlappingWeapon(AWeapon* Weapon)
{
	// This will only be called on the server
	if (OverlappingWeapon)
	{
		OverlappingWeapon->ShowPickUpWidget(false);
		IHighlightable::Execute_UnHighlight(OverlappingWeapon);
	}
	
	OverlappingWeapon = Weapon;
	if (IsLocallyControlled())
	{
		// Only the locally controlled pawn should see the widget
		if (OverlappingWeapon)
		{
			OverlappingWeapon->ShowPickUpWidget(true);
			IHighlightable::Execute_Highlight(OverlappingWeapon);
		}
	}
}

AWeapon* ALumine::GetEquippedWeapon()
{
	if (CombatComponent == nullptr)
	{
		return nullptr;
	}
	
	return CombatComponent->EquippedWeapon;
}

bool ALumine::bIsMuzzleBlocked()
{
	if (!IsValid(CombatComponent) || !bIsWeaponAiming()) return false;
	
	return CombatComponent->IsMuzzleBlocked();
}

FVector ALumine::GetHitTarget() const
{
	if (!IsValid(CombatComponent)) return FVector();
	
	return CombatComponent->HitTarget;
}

ECombatState ALumine::GetCombatState() const
{
	if (!IsValid(CombatComponent)) return ECombatState::ECS_MAX;
	return CombatComponent->CombatState;
}

void ALumine::SetOverlappingBombPlanter(ABombPlanter* BombPlanter)
{
	OverlappingBombPlanter = BombPlanter;
}

bool ALumine::bIsWeaponEquipped()
{
	return (IsValid(CombatComponent) && IsValid(CombatComponent->EquippedWeapon));
}

bool ALumine::bIsWeaponAiming()
{
	return (IsValid(CombatComponent) && IsValid(CombatComponent->EquippedWeapon) && CombatComponent->bIsAiming);
}

void ALumine::SetAO_Pitch()
{
	// Set the AO_Pitch
	AO_Pitch = GetBaseAimRotation().Pitch;
	if (AO_Pitch > 90.f && !IsLocallyControlled())
	{
		// Perform correction
		// Map the value from [270,360] to [-90,0]
		FVector2D InRange(270.f, 360.f);
		FVector2D OutRange(-90.f, 0.f);
		AO_Pitch = FMath::GetMappedRangeValueClamped(InRange, OutRange, AO_Pitch);
	}
}

void ALumine::AimOffset(float DeltaTime)
{
	if (CombatComponent && CombatComponent->EquippedWeapon == nullptr) return;
	
	FVector Velocity = GetVelocity();
	float Speed = Velocity.Size2D();
	bool bIsInAir = GetCharacterMovement()->IsFalling();
	
	// Standing still and not jumping, only applying this when the player is in the idle state
	if (Speed == 0.f && !bIsInAir)
	{
		bRotateRootBone = true;
		bUseControllerRotationYaw = true;
		FRotator CurrentAimRotation = FRotator(0.f, GetBaseAimRotation().Yaw, 0.f);
		FRotator DeltaAimRotation = UKismetMathLibrary::NormalizedDeltaRotator(CurrentAimRotation, StartingAimRotation);
		AO_Yaw = DeltaAimRotation.Yaw;
		if (TurningInPlace == ETurningInPlace::ETIP_NotTurning)
		{
			InterpAO_Yaw = AO_Yaw;
		}
		TurnInPlace(DeltaTime);
	}
	
	// Get base aim rotation and store that variable, when moving, set AO_Yaw to zero
	if (Speed > 0.f || bIsInAir)
	{
		bRotateRootBone = false;
		bUseControllerRotationYaw = true;
		StartingAimRotation = FRotator(0.f, GetBaseAimRotation().Yaw, 0.f);
		AO_Yaw = 0.f;
		TurningInPlace = ETurningInPlace::ETIP_NotTurning;
	}
	
	SetAO_Pitch();
}

void ALumine::SimProxiesTurn()
{
	if (!IsValid(CombatComponent) || !IsValid(CombatComponent->EquippedWeapon)) return;
	
	bRotateRootBone = false;
	FVector Velocity = GetVelocity();
	float Speed = Velocity.Size2D();
	if (Speed > 0.f)
	{
		TurningInPlace = ETurningInPlace::ETIP_NotTurning;
		return;
	}
	
	ProxyRotationLastFrame = ProxyRotation;
	ProxyRotation = GetActorRotation();
	// 注意：SimProxy的逻辑和普通的不一样，它通过计算旋转的Delta（旋转的速度）来判断是否需要播放旋转的动画。
	ProxyYaw = UKismetMathLibrary::NormalizedDeltaRotator(ProxyRotation, ProxyRotationLastFrame).Yaw;
	
	if (FMath::Abs(ProxyYaw) > TurnThreshold)
	{
		if (ProxyYaw > TurnThreshold)
		{
			TurningInPlace = ETurningInPlace::ETIP_Right;
		}
		else if (ProxyYaw < -TurnThreshold)
		{
			TurningInPlace = ETurningInPlace::ETIP_Left;
		}
		else
		{
			TurningInPlace = ETurningInPlace::ETIP_NotTurning;
		}
		return;
	}
	
	TurningInPlace = ETurningInPlace::ETIP_NotTurning;
	
}

void ALumine::TurnInPlace(float DeltaTime)
{
	if (AO_Yaw > 60.f)
	{
		TurningInPlace = ETurningInPlace::ETIP_Right;
	}
	else if (AO_Yaw < -60.f)
	{
		TurningInPlace = ETurningInPlace::ETIP_Left;
	}
	
	if (TurningInPlace != ETurningInPlace::ETIP_NotTurning)
	{
		// It means the character is turning either left or right, in the case, we will interp the AO_Yaw to zero
		InterpAO_Yaw = FMath::FInterpTo(InterpAO_Yaw, 0.f, DeltaTime, 5.f);
		AO_Yaw = InterpAO_Yaw;
		// Check if turned enough
		if (FMath::Abs(AO_Yaw) < 15.f)
		{
			TurningInPlace = ETurningInPlace::ETIP_NotTurning;
			StartingAimRotation = FRotator(0.f, GetBaseAimRotation().Yaw, 0.f);
		}
	}
}

void ALumine::HideCameraWhenClose()
{
	if (!IsLocallyControlled() || !IsValid(CombatComponent)) return;
	
	if (bIsEliminated) return;
	
	const bool bSniperAiming = bIsWeaponAiming() &&
		CombatComponent->EquippedWeapon->WeaponType == EWeaponType::EWT_SniperRifle 
		&& CombatComponent->CombatState != ECombatState::ECS_Reloading && !CombatComponent->IsMuzzleBlocked();
	
	const bool bCameraClose = (Camera->GetComponentLocation() - GetActorLocation()).Size() < CameraThreshold;

	if (bCameraClose || bSniperAiming)
	{
		GetMesh()->SetVisibility(false);
		if (IsValid(CombatComponent->EquippedWeapon))
		{
			CombatComponent->EquippedWeapon->GetWeaponMesh()->bOwnerNoSee = true;
		}
	}
	else
	{
		GetMesh()->SetVisibility(true);
		if (IsValid(CombatComponent->EquippedWeapon))
		{
			CombatComponent->EquippedWeapon->GetWeaponMesh()->bOwnerNoSee = false;
		}
	}
}

void ALumine::Receive_PointDamage(AActor* DamagedActor, float Damage, AController* InstigatedBy, FVector HitLocation,
	UPrimitiveComponent* FHitComponent, FName BoneName, FVector ShotFromDirection, const UDamageType* DamageType,
	AActor* DamageCauser)
{
	// 真正减少血量的地方，这些行为都是在服务器上完成的，当CurrentHealth变量变化的时候，
	// 服务器就会复制数据到客户端，客户端发现变量变化，便会自己执行OnRep函数。
	CurrentHealth = FMath::Clamp(CurrentHealth - Damage, 0.f, MaxHealth);
	
	// 元素附着和反应统一交给组件处理，组件内部自行做权威判定与组播表现。
	// 只有真正的元素子弹才触发，反应追加伤害用的是基类UDamageType。
	const UElementBullet* ElementBullet = Cast<UElementBullet>(DamageType);
	if (IsValid(ElementBullet) && IsValid(ElementAttachComponent))
	{
		ALuminePlayerController* AttackerController = Cast<ALuminePlayerController>(InstigatedBy);
		ElementAttachComponent->OnElementHit(AttackerController, ElementBullet->ElementType, Damage);
	}
	
	UpdateHUDHealth();
	PlayHitReactMontage();
	
	if (CurrentHealth == 0.f)
	{
		ALumineGameMode* LumineGameMode = GetWorld()->GetAuthGameMode<ALumineGameMode>();
        if (IsValid(LumineGameMode))
        {
        	LuminePlayerController = LuminePlayerController==nullptr? Cast<ALuminePlayerController>(Controller) : LuminePlayerController;
        	ALuminePlayerController* AttackerController = Cast<ALuminePlayerController>(InstigatedBy);
        	LumineGameMode->PlayerEliminated(this, LuminePlayerController, AttackerController);
        }
	}

}

bool ALumine::IsPointInHeadShotBox(const FVector& WorldPoint) const
{
	UBoxComponent* const* HeadBoxPtr = HitCollisionBoxes.Find(FName("head"));
	if (!HeadBoxPtr || !IsValid(*HeadBoxPtr)) return false;

	// 把世界命中点转换到头部盒子的局部空间，
	// 再与未缩放的 extent 逐轴比较。HitBox 平时 NoCollision，无法靠命中组件判断，只能几何检测。
	const FVector LocalPoint = (*HeadBoxPtr)->GetComponentTransform().InverseTransformPosition(WorldPoint);
	const FVector Extent = (*HeadBoxPtr)->GetUnscaledBoxExtent();

	return FMath::Abs(LocalPoint.X) <= Extent.X
		&& FMath::Abs(LocalPoint.Y) <= Extent.Y
		&& FMath::Abs(LocalPoint.Z) <= Extent.Z;
}

void ALumine::PlayHeadShotEffects(FVector HitLocation)
{
	if (IsValid(HeadShotSound))
	{
		UGameplayStatics::PlaySoundAtLocation(GetWorld(), HeadShotSound, HitLocation, FRotator::ZeroRotator);
	}
	if (IsValid(CombatComponent))
	{
		CombatComponent->VisualHeadShotOffset = HeadShotOffset;
	}
}

void ALumine::SetTeamColor(ETeam InTeam)
{

	if (!IsValid(RedOutfitMaterial) || !IsValid(GetMesh())) return;

	// 记录已应用的队伍，供 InitializeTeam 去重，避免每帧 SetMaterial 覆盖溶解材质。
	LastAppliedTeamColor = InTeam;

	if (InTeam == ETeam::ET_RedTeam)
	{
		GetMesh()->SetMaterial(0, RedOutfitMaterial);
		DissolveMaterialInstance_Slot1 = DissolveMaterialInstance_Slot1_Red;
	}
}

void ALumine::ResetHealthForNewRound()
{
	CurrentHealth = MaxHealth;
	UpdateHUDHealth();

	// 回合切换时若角色恰好处于换弹中，换弹蒙太奇会被回合过渡打断，
	// 完成 Notify（普通枪的 FinishReloading / 霰弹的 ReloadShotgunShell）不再触发，
	// CombatState 残留 Reloading → 下一回合 Reload() 的 gate 永久拒绝，无法换弹。
	// 这里按"打断换弹"收尾（与切枪/丢枪/淘汰同一路径，服务器权威、幂等）：
	// FinishReload 只清 CombatState + 停蒙太奇，不碰弹药——霰弹枪已逐发装入的照常保留。
	if (IsValid(CombatComponent))
	{
		CombatComponent->FinishReload();
	}

	// 幸存玩家跨回合只传送、不换 Pawn，需在此手动清零连杀计数；
	// 阵亡玩家走 RequestRespawn 生成新 Pawn，计数随旧 Pawn 销毁自然归零。
	ConsecutiveKillsInLife = 0;
}

bool ALumine::CheckIsDealingWithBomb()
{
	const ECombatState State = GetCombatState();
	if (State != ECombatState::ECS_BombPlanting && State != ECombatState::ECS_BombDefusing) return false;

	// 本地即时反馈：清 HUD（只有本地控制器持有 HUD）
	if (IsLocallyControlled() && IsValid(LuminePlayerController))
	{
		LuminePlayerController->ClearHUDBombDealing();
	}

	// 权威打断：服务器清 Timer + 改状态（客户端调用走 RPC，服务器本地直接执行）
	CombatComponent->Server_InterruptBombAction();
	return true;
}

bool ALumine::CanInteractWithBombPlanter(ABombPlanter* Planter) const
{
	if (!IsValid(Planter)) return false;
	
	const ALuminePlayerState* LocalPlayerState = IsValid(LuminePlayerState) ? LuminePlayerState : GetPlayerState<ALuminePlayerState>();
	if (!IsValid(LocalPlayerState)) return false;
	
	const ALuminePlayerController* LocalPlayerController = Cast<ALuminePlayerController>(Controller);
	if (!IsValid(LocalPlayerController)) return false;

	const ELumineMatchState MatchState = LocalPlayerController->GetLumineMatchState();
	const EBombPlanterState PlanterState = Planter->GetPlanterState();

	switch (LocalPlayerState->Team)
	{
	case ETeam::ET_RedTeam:
		if (MatchState != ELumineMatchState::ELMS_InMatch) return false;
		if (PlanterState != EBombPlanterState::EBPS_Idle) return false;
		for (TActorIterator<ABombPlanter> It(GetWorld()); It; ++It)
		{
			if ((*It)->GetPlanterState() != EBombPlanterState::EBPS_Idle)
			{
				return false;
			}
		}
		return true;
		
	case ETeam::ET_BlueTeam:
		return MatchState == ELumineMatchState::ELMS_BombPlanted && PlanterState == EBombPlanterState::EBPS_Planted;
		
	default:
		// 无队伍：一律不允许。
		return false;
	}
}

void ALumine::AttackerPlayEliminationSound()
{
	// 服务器权威入口（由 GameMode::PlayerEliminated 在非友伤击杀时调用）。
	// 用"本条命内的连续击杀数"作为连杀音效索引，而不是整局累计的 PlayerState.Kills：
	// 连杀 1 / 2 / 3 分别对应 EliminationSound 中的 key 1 / 2 / 3。
	// 阵亡重建 Pawn / 幸存跨回合 ResetHealthForNewRound 都会清零，一条命内从 1 重新计。
	if (!HasAuthority()) return;

	const int32 KillStreak = ++ConsecutiveKillsInLife;

	// 关键：Client RPC 只下发到拥有该 Pawn 的客户端，让每个攻击者只听到自己的连杀音效。
	// 不能在服务器直接 PlaySound2D —— 服务器没有音频设备，远程客户端也不会执行。
	Client_PlayEliminationSound(KillStreak);
}

void ALumine::Client_PlayEliminationSound_Implementation(int32 KillStreak)
{
	USoundBase** ValuePtr = EliminationSound.Find(KillStreak);
	if (!ValuePtr || !IsValid(*ValuePtr)) return;

	UGameplayStatics::PlaySound2D(this, *ValuePtr);
}

void ALumine::UpdateBombPlanterPrompt()
{
	// bIsAbleToPlantBomb 由 Overlap 维护（是否站在箱子旁）。
	// CanInteract 再叠加队伍 + 阶段：红队放弹后、蓝队放弹前都为 false。
	// 换弹期间不显示交互提示：交互入口已被 Reloading 门禁挡住，若提示仍亮着，
	// 玩家按 E 无反应会误以为交互坏了。本函数每帧调用，状态一变提示自动收起。
	const bool bNotReloading = !IsValid(CombatComponent) ||
		CombatComponent->GetCombatState() != ECombatState::ECS_Reloading;
	const bool bShouldShow = bNotReloading && bIsAbleToDealBomb &&
		IsValid(OverlappingBombPlanter) && CanInteractWithBombPlanter(OverlappingBombPlanter);

	// 仅在显示状态翻转时写组件，避免每帧 SetVisibility / SetOverlayMaterial。
	if (bShouldShow == bBombPromptShown) return;
	bBombPromptShown = bShouldShow;

	if (bShouldShow)
	{
		LastPromptBombPlanter = OverlappingBombPlanter;
		OverlappingBombPlanter->Highlight();
		OverlappingBombPlanter->ShowPlantWidget(true);
	}
	else
	{
		// 此刻 OverlappingBombPlanter 可能已被 EndOverlap 置空，
		// 必须用缓存指针才能找到刚才那个箱子把提示收掉。
		if (LastPromptBombPlanter.IsValid())
		{
			LastPromptBombPlanter->UnHighlight();
			LastPromptBombPlanter->ShowPlantWidget(false);
			LastPromptBombPlanter.Reset();
		}
	}
}

void ALumine::PlayFireMontage()
{
	if (!bIsWeaponAiming()) return;

	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!IsValid(AnimInstance) || !IsValid(FireWeaponMontage)) return;

	FName SectionName = FName("RifleAim");
	AnimInstance->Montage_JumpToSection(SectionName);
	AnimInstance->Montage_Play(FireWeaponMontage);

}

void ALumine::PlayHitReactMontage()
{
	if (!IsValid(CombatComponent) || !IsValid(CombatComponent->EquippedWeapon)) return;

	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!IsValid(AnimInstance) || !IsValid(HitReactMontage)) return;
	
	//FName SectionName = FName("HitFromLeft");
	//AnimInstance->Montage_JumpToSection(SectionName);
	// AnimInstance->Montage_Play(HitReactMontage);
	
	PlayRandomMontageSection(HitReactMontage);
}

void ALumine::PlayEliminatedMontage()
{
	
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!IsValid(AnimInstance) || !IsValid(EliminatedMontage)) return;
	
	//AnimInstance->Montage_Play(EliminatedMontage);
	
	PlayRandomMontageSection(EliminatedMontage);
}

void ALumine::PlayReloadMontage()
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!IsValid(AnimInstance) || !IsValid(ReloadMontage)) return;
	if (IsValid(CombatComponent) && IsValid(CombatComponent->EquippedWeapon))
	{
		FName SectionName;
		switch (CombatComponent->EquippedWeapon->WeaponType)
		{
		case EWeaponType::EWT_Rifle:
			SectionName = FName("RifleReload");
			break;
		case EWeaponType::EWT_SMG:
			SectionName = FName("SMGReload");
			break;
		case EWeaponType::EWT_SniperRifle:
			SectionName = FName("SniperRifleReload");
			break;
		case EWeaponType::EWT_Shotgun:
			SectionName = FName("ShotgunReload");
			break;
		case EWeaponType::EWT_Pistol:
			SectionName = FName("PistolReload");
			break;
		case EWeaponType::EWT_Revolver:
			SectionName = FName("RevolverReload");
			break;
		default:
			SectionName = FName("RifleReload");
		}
		
		AnimInstance->Montage_Play(ReloadMontage);
		AnimInstance->Montage_JumpToSection(SectionName);
	}
	

}

void ALumine::StopReloadMontage()
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!IsValid(AnimInstance) || !IsValid(ReloadMontage)) return;

	// 停止播放Montage。
	AnimInstance->Montage_Stop(0.2f, ReloadMontage);
}

void ALumine::PlayPlantBombFX()
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (IsValid(AnimInstance) && IsValid(PlantBombMontage))
	{
		AnimInstance->Montage_Play(PlantBombMontage);
	}
	
	if (IsValid(OverlappingBombPlanter) && IsValid(OverlappingBombPlanter->GetPlantingSound()))
	{
		PlantBombSoundComponent = UGameplayStatics::SpawnSoundAtLocation(this, OverlappingBombPlanter->GetPlantingSound(),
			OverlappingBombPlanter->GetActorLocation(), FRotator::ZeroRotator);
	}
}

void ALumine::StopPlantBombFX()
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (IsValid(AnimInstance) && IsValid(PlantBombMontage))
	{
		AnimInstance->Montage_Stop(0.2f, PlantBombMontage);
	}
	
	if (PlantBombSoundComponent.IsValid())
	{
		PlantBombSoundComponent.Get()->Stop();
	}
	// 终止对PlantSound的观察。
	PlantBombSoundComponent.Reset();
}

void ALumine::PlayDefuseBombFX()
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (IsValid(AnimInstance) && IsValid(DefuseBombMontage))
	{
		AnimInstance->Montage_Play(DefuseBombMontage);
	}
	
	if (IsValid(OverlappingBombPlanter) && IsValid(OverlappingBombPlanter->GetDefusingSound()))
	{
		// 同上：拆除时 OverlappingWeapon 通常为空，改用已验证有效的炸弹箱位置。
		DefuseBombSoundComponent = UGameplayStatics::SpawnSoundAtLocation(this, OverlappingBombPlanter->GetDefusingSound(),
			OverlappingBombPlanter->GetActorLocation(), FRotator::ZeroRotator);
	}
}

void ALumine::StopDefuseBombFX()
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (IsValid(AnimInstance) && IsValid(DefuseBombMontage))
	{
		AnimInstance->Montage_Stop(0.2f, DefuseBombMontage);
	}
	
	if (DefuseBombSoundComponent.IsValid())
	{
		DefuseBombSoundComponent.Get()->Stop();
	}
	DefuseBombSoundComponent.Reset();
}

void ALumine::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();
	
	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = 
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			// 添加输入映射上下文，优先级0
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}
	}
}

void ALumine::Multicast_Hit_Implementation()
{
	if (!bIsEliminated)
	{
		PlayHitReactMontage();
	}
}

void ALumine::Multicast_BroadcastElimination_Implementation(ALuminePlayerState* AttackerState,
	ALuminePlayerState* VictimState)
{
	const IOnlineIdentityPtr Identity = Online::GetSubsystem(GetWorld())->GetIdentityInterface();
	FString AttackerName = AttackerState->GetPlayerSteamName();
	FString VictimName   = VictimState->GetPlayerSteamName();
	
	// Multicast期间，各自找到各自的Controller，更新自己的HUD。
	ALuminePlayerController* LocalLuminePC = Cast<ALuminePlayerController>(GetGameInstance()->GetFirstLocalPlayerController());
	if (IsValid(LocalLuminePC))
	{
		LocalLuminePC->SetEliminationBroadcast(AttackerName, VictimName);
	}
}

void ALumine::Multicast_PlantBombBroadcast_Implementation()
{
	// Only Run on the SERVER.
	
	PlayPlantBombFX();
}

void ALumine::Multicast_DefuseBombBroadcast_Implementation()
{
	// Only Run on the SERVER.
	
	PlayDefuseBombFX();
}

void ALumine::Multicast_InterruptPlantingBroadcast_Implementation()
{
	StopPlantBombFX();
}

void ALumine::Multicast_InterruptDefusingBroadcast_Implementation()
{
	StopDefuseBombFX();
}

bool ALumine::bIsInputLocked() const
{
	// 输入锁由三个状态驱动：
	//   可交互面板打开（购买板 / 设置菜单）→ 锁住视角/开火/丢枪/换枪等，
	//     让光标稳定停在按钮/滑块上（拖滑块时不会转身或开火）；
	//   死亡观战中 → 锁住全部游戏输入（Move/Look/Fire...），只留观战切换 Action（不走本门禁）。
	// 注意：Move 另有独立的 WarmUp 门禁（见 Move），不受本函数放行影响。
	// 用 BeginPlay 缓存的 LuminePlayerController，避免每次输入回调都做 Cast。
	return IsValid(LuminePlayerController) &&
		(LuminePlayerController->IsInteractivePanelOpen() || LuminePlayerController->IsSpectating());
}

void ALumine::Move(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	// Move 是高频调用，直接用缓存成员，避免每帧 Cast。
	if (IsValid(LuminePlayerController) && LuminePlayerController->IsInWarmUp()) return;
	if (CheckIsDealingWithBomb()) return;

	// 1. 取出2D输入向量 (X=左右, Y=前后)
	FVector2D MovementVector = Value.Get<FVector2D>();

	if (Controller == nullptr) return;

	// 2. 取控制器当前Yaw，只保留水平方向旋转
	const FRotator YawRotation(0, Controller->GetControlRotation().Yaw, 0);

	// 3. 计算世界空间的前方向、右方向
	const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	// 4. 施加移动输入
	AddMovementInput(ForwardDirection, MovementVector.Y);
	AddMovementInput(RightDirection, MovementVector.X);
}

FRotator ALumine::GetViewRotation() const
{
	// 本地玩家：用真实 ControlRotation（SpringArm 原本的行为），保证操作零延迟。
	if (IsLocallyControlled())
	{
		return Super::GetViewRotation();
	}

	// 模拟代理（被观战的其他客户端玩家）：本端没有他的 Controller，
	// Super::GetViewRotation() 会回退到 GetActorRotation()，丢失 Pitch 且 Yaw 受身体朝向影响。
	// 改用服务器复制下来的权威视角旋转，观战相机才能与本人视角一致。
	return ReplicatedViewRotation;
}

void ALumine::Look(const FInputActionValue& Value)
{
	// 与其它输入回调保持一致：WarmUp（打开购买板买枪）等锁定阶段禁止转动视角。
	// 之前唯独 Look 没加这道门禁，导致购买板打开后鼠标移动仍在转视角，
	// 光标无法稳定停在按钮上点击（表现为"按左键却在转视角、点不到按钮"）。
	if (bIsInputLocked()) return;

	FVector2D LookAxisVector = Value.Get<FVector2D>();

	if (Controller == nullptr) return;

	// 乘以玩家在设置菜单里设定的灵敏度倍率。
	// 每次从缓存指针读最新值，拖滑块后立即生效；未取到时回退 1.0（等价原行为）。
	const float Sensitivity = IsValid(CachedGameInstance) ? CachedGameInstance->GetLookSensitivity() : 1.0f;
	AddControllerYawInput(LookAxisVector.X * Sensitivity);
	AddControllerPitchInput(LookAxisVector.Y * Sensitivity);
}

void ALumine::Jump_Action(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	if (ElementAttachComponent->GetIsLumineSlowedDown()) return;
	if (CheckIsDealingWithBomb()) return;

	if (bAbleJumpAgain && !GetCharacterMovement()->IsFalling() && !IsCrouched())
	{
		Super::Jump();
		bAbleJumpAgain = false;
		bWantsToJump = true;
	}
}

void ALumine::JumpRestart()
{
	bAbleJumpAgain = true;
	GetWorldTimerManager().ClearTimer(JumpTimerHandle);
}

void ALumine::UpdateDissolveMaterial(float DissolveValue)
{
	if (IsValid(DynamicDissolveMaterialInstance_Slot1) && IsValid(DynamicDissolveMaterialInstance_Slot2) 
		&& IsValid(DynamicDissolveMaterialInstance_Slot3) && IsValid(DynamicDissolveMaterialInstance_Slot4))
	{
		// Called every frame, get material updated every frame.
		DynamicDissolveMaterialInstance_Slot1->SetScalarParameterValue(TEXT("Dissolve"), DissolveValue);
		DynamicDissolveMaterialInstance_Slot2->SetScalarParameterValue(TEXT("Dissolve"), DissolveValue);
		DynamicDissolveMaterialInstance_Slot3->SetScalarParameterValue(TEXT("Dissolve"), DissolveValue);
		DynamicDissolveMaterialInstance_Slot4->SetScalarParameterValue(TEXT("Dissolve"), DissolveValue);
	}
}

void ALumine::StartDissolve()
{
	DissolveTrack.BindDynamic(this, &ALumine::UpdateDissolveMaterial);
	if (IsValid(DissolveCurve) && IsValid(DissolveTimeline))
	{
		DissolveTimeline->AddInterpFloat(DissolveCurve, DissolveTrack);
		DissolveTimeline->Play(); 
	}
}

void ALumine::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	
	bWantsToJump = false;
	GetWorldTimerManager().SetTimer(JumpTimerHandle, this, &ALumine::JumpRestart, 0.5f, false);
}

void ALumine::OnRep_ReplicatedMovement()
{
	// Called when actors movement changed and get replicated
	Super::OnRep_ReplicatedMovement();
	
	SimProxiesTurn();
	MovementReplicationRefreshTime = 0.f;
}

void ALumine::Crouch_Press(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	if (ElementAttachComponent->GetIsLumineSlowedDown()) return;
	if (CheckIsDealingWithBomb()) return;
	
	Super::Crouch();
}

void ALumine::Crouch_Release(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	if (ElementAttachComponent->GetIsLumineSlowedDown()) return;
	if (CheckIsDealingWithBomb()) return;
	
	Super::UnCrouch();
}

void ALumine::Aim_Press(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	if (IsValid(LuminePlayerController) && LuminePlayerController->IsInWarmUp()) return;
	if (ElementAttachComponent->GetIsLumineSlowedDown()) return;
	if (CheckIsDealingWithBomb()) return;
	
	if (!IsValid(CombatComponent)) return;

	CombatComponent->SetAiming(true);
}

void ALumine::Aim_Release(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	if (ElementAttachComponent->GetIsLumineSlowedDown()) return;
	if (CheckIsDealingWithBomb()) return;
	
	if (!IsValid(CombatComponent)) return;

	CombatComponent->SetAiming(false);
}

void ALumine::Fire_Press(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	if (IsValid(LuminePlayerController) && LuminePlayerController->IsInWarmUp()) return;
	if (CheckIsDealingWithBomb()) return;
	if (bIsWeaponAiming())
	{
		CombatComponent->FireButtonPressed(true);
	}
}

void ALumine::Fire_Release(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	if (CheckIsDealingWithBomb()) return;
	if (IsValid(CombatComponent) && IsValid(GetEquippedWeapon()))
	{
		CombatComponent->FireButtonPressed(false);
	}
}

void ALumine::ShowMouseCursor_Press(const FInputActionValue& Value)
{
	// 长按期间显示鼠标光标：输入回调只在本地控制的 Pawn 上运行，Controller 即本地 PlayerController。
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!IsValid(PC)) return;

	PC->SetShowMouseCursor(true);

	// 只 SetShowMouseCursor 在 GameOnly 下光标仍会被视口捕获（锁在中心、无法移动）。
	// 切到 GameAndUI 才能让光标真正显示并移动/点击 UI，同时保留游戏输入。
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(InputMode);
}

void ALumine::ShowMouseCursor_Release(const FInputActionValue& Value)
{
	// 走统一刷新：若面板仍开着就保持 GameAndUI + 光标（否则会把面板的鼠标误关掉，点不到按钮）；
	// 没有面板时才恢复 GameOnly + 隐藏光标。
	ALuminePlayerController* LuminePC = Cast<ALuminePlayerController>(GetController());
	if (!IsValid(LuminePC)) return;

	LuminePC->RefreshUIMouseMode();
}

void ALumine::SpectateNext_Action(const FInputActionValue& Value)
{
	// 故意不检查 bIsInputLocked：观战时它恒为 true，但切换目标必须可用。
	// 仅当本地 Controller 确实在观战时，才把左键转成切换目标。
	if (IsValid(LuminePlayerController) && LuminePlayerController->IsSpectating())
	{
		LuminePlayerController->CycleSpectateTarget();
	}
}

void ALumine::Equip_Action(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	if (!IsValid(CombatComponent)) return;

	// 换弹期间禁止一切 E 键交互（捡枪 / 下包 / 拆弹）。
	// 根因：PlantBomb/DefuseBomb 内部虽有 CombatState != Unoccupied 的权威门禁会被挡住，
	// 但下方调用它们的 Multicast_PlantBombBroadcast / Multicast_DefuseBombBroadcast 是无条件
	// 播放动画的——换弹时按 E 会出现"下包逻辑没执行、下包蒙太奇却照播并打断换弹蒙太奇"，
	// 导致 Notify 丢失、换弹卡死，且表现与逻辑不一致。统一在交互入口挡住，权威与表现一起禁。
	if (CombatComponent->GetCombatState() == ECombatState::ECS_Reloading) return;
	
	if (HasAuthority())
	{
		if (!bIsAbleToDealBomb)
		{
			CombatComponent->EquipWeapon(OverlappingWeapon);		
		}
		
		// 权威门禁：队伍 + 比赛阶段都满足才允许互动。
		// 红队放完炸弹（BombPlanted）后 CanInteract 返回 false，无法再次安放；
		// 蓝队在安放前（InMatch）返回 false，无法提前拆除。
		if (bIsAbleToDealBomb && CanInteractWithBombPlanter(OverlappingBombPlanter))
		{
			if (LuminePlayerState->Team == ETeam::ET_RedTeam)
			{
				CombatComponent->PlantBomb(OverlappingBombPlanter);
				Multicast_PlantBombBroadcast();
			}
			else if (LuminePlayerState->Team == ETeam::ET_BlueTeam)
			{
				CombatComponent->DefuseBomb(OverlappingBombPlanter);
				Multicast_DefuseBombBroadcast();
			}
		}

	}
	else
	{
		Server_EquipButtonPressed();
	}
	
}

void ALumine::Server_EquipButtonPressed_Implementation()
{
	// RPC execution on the SERVER.
	if (CombatComponent)
	{
		// 服务器权威门禁：客户端能绕过本地 Reloading 检查直接发 RPC（或本地副本滞后），
		// 这里必须用服务器权威 CombatState 再挡一次，否则换弹时远程客户端仍能触发下包
		// 广播动画（PlantBomb 内部门禁只挡逻辑、挡不住外层 Multicast 的表现）。
		if (CombatComponent->GetCombatState() == ECombatState::ECS_Reloading) return;

		if (!bIsAbleToDealBomb)
		{
			CombatComponent->EquipWeapon(OverlappingWeapon);
		}
		
		// 服务器权威门禁：客户端能伪造 bIsAbleToPlantBomb / 按键，
		// 但队伍和 MatchState 都取自服务器，这里必须重新判定。
		if (bIsAbleToDealBomb && CanInteractWithBombPlanter(OverlappingBombPlanter))
		{
			if (LuminePlayerState->Team == ETeam::ET_RedTeam)
			{
				CombatComponent->PlantBomb(OverlappingBombPlanter);
				Multicast_PlantBombBroadcast();
			}
			else if (LuminePlayerState->Team == ETeam::ET_BlueTeam)
			{
				CombatComponent->DefuseBomb(OverlappingBombPlanter);
				Multicast_DefuseBombBroadcast();
			}
		}
	}
}

void ALumine::Drop_Action(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	if (!IsValid(CombatComponent)) return;
	
	if (HasAuthority())
	{
		CombatComponent->DropWeapon();
	}
	else
	{
		Server_Drop_Action();
	}
}

void ALumine::Server_Drop_Action_Implementation()
{
	CombatComponent->DropWeapon();
}

void ALumine::Reload_Action(const FInputActionValue& Value)
{
	if (bIsInputLocked()) return;
	if (IsValid(CombatComponent))
	{
		CombatComponent->Reload();
	}
}

void ALumine::CheckKDTable_Action(const FInputActionValue& Value)
{
	if (IsValid(LuminePlayerController))
	{
		LuminePlayerController->ToggleScoreboard();
	}
}

void ALumine::ShowPurchaseBoard_Action(const FInputActionValue& Value)
{
	if (IsValid(LuminePlayerController))
	{
		LuminePlayerController->TogglePurchaseBoard();
	}
}

void ALumine::OnRep_OverlappingWeapon(AWeapon* LastWeapon)
{
	// If we end the overlap, the OverlappingWeapon Ptr will immediately become a nullptr,
	// however, the LastWeapon Ptr will still be valid.
	// The value LastWeapon will be the last variable of the weapon before it gets replicated
	if (OverlappingWeapon)
	{
		OverlappingWeapon->ShowPickUpWidget(true);
		IHighlightable::Execute_Highlight(OverlappingWeapon);
	}
	if (LastWeapon)
	{
		LastWeapon->ShowPickUpWidget(false);
		IHighlightable::Execute_UnHighlight(LastWeapon);
	}
}

void ALumine::OnRep_CurrentHealth()
{
	// Function get called when current health changed.
	UpdateHUDHealth();
}

void ALumine::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	
	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ALumine::Move);
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ALumine::Look);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Triggered, this, &ALumine::Jump_Action);
		EnhancedInput->BindAction(EquipAction, ETriggerEvent::Triggered, this, &ALumine::Equip_Action);
		EnhancedInput->BindAction(DropAction, ETriggerEvent::Triggered, this, &ALumine::Drop_Action);
		EnhancedInput->BindAction(ReloadAction, ETriggerEvent::Triggered, this, &ALumine::Reload_Action);
		EnhancedInput->BindAction(CheckKDTableAction, ETriggerEvent::Started, this, &ALumine::CheckKDTable_Action);
		EnhancedInput->BindAction(ShowPurchaseBoardAction, ETriggerEvent::Started, this, &ALumine::ShowPurchaseBoard_Action);
		EnhancedInput->BindAction(CrouchAction, ETriggerEvent::Started, this, &ALumine::Crouch_Press);
		EnhancedInput->BindAction(CrouchAction, ETriggerEvent::Completed, this, &ALumine::Crouch_Release);
		EnhancedInput->BindAction(AimAction, ETriggerEvent::Started, this, &ALumine::Aim_Press);
		EnhancedInput->BindAction(AimAction, ETriggerEvent::Completed, this, &ALumine::Aim_Release);
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Started, this, &ALumine::Fire_Press);
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Completed, this, &ALumine::Fire_Release);
		EnhancedInput->BindAction(ShowMouseCursorAction, ETriggerEvent::Started, this, &ALumine::ShowMouseCursor_Press);
		EnhancedInput->BindAction(ShowMouseCursorAction, ETriggerEvent::Completed, this, &ALumine::ShowMouseCursor_Release);
		// 观战切换目标：死亡观战期间左键触发。回调不走 bIsInputLocked，保证死亡后仍可用。
		EnhancedInput->BindAction(SpectateNextAction, ETriggerEvent::Started, this, &ALumine::SpectateNext_Action);
	}
	
}

void ALumine::SetUpHitBoxes()
{
	Head = CreateDefaultSubobject<UBoxComponent>(TEXT("Head"));
	Head->SetupAttachment(GetMesh(), FName("head"));
	Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("head"), Head);

	Clavicle_L = CreateDefaultSubobject<UBoxComponent>(TEXT("Clavicle_L"));
	Clavicle_L->SetupAttachment(GetMesh(), FName("clavicle_l"));
	Clavicle_L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("clavicle_l"), Clavicle_L);

	Clavicle_R = CreateDefaultSubobject<UBoxComponent>(TEXT("Clavicle_R"));
	Clavicle_R->SetupAttachment(GetMesh(), FName("clavicle_r"));
	Clavicle_R->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("clavicle_r"), Clavicle_R);

	UpperArm_L = CreateDefaultSubobject<UBoxComponent>(TEXT("UpperArm_L"));
	UpperArm_L->SetupAttachment(GetMesh(), FName("upperarm_l"));
	UpperArm_L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("upperarm_l"), UpperArm_L);

	UpperArm_R = CreateDefaultSubobject<UBoxComponent>(TEXT("UpperArm_R"));
	UpperArm_R->SetupAttachment(GetMesh(), FName("upperarm_r"));
	UpperArm_R->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("upperarm_r"), UpperArm_R);

	LowerArm_L = CreateDefaultSubobject<UBoxComponent>(TEXT("LowerArm_L"));
	LowerArm_L->SetupAttachment(GetMesh(), FName("lowerarm_l"));
	LowerArm_L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("lowerarm_l"), LowerArm_L);

	LowerArm_R = CreateDefaultSubobject<UBoxComponent>(TEXT("LowerArm_R"));
	LowerArm_R->SetupAttachment(GetMesh(), FName("lowerarm_r"));
	LowerArm_R->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("lowerarm_r"), LowerArm_R);

	Hand_L = CreateDefaultSubobject<UBoxComponent>(TEXT("Hand_L"));
	Hand_L->SetupAttachment(GetMesh(), FName("hand_l"));
	Hand_L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("hand_l"), Hand_L);

	Hand_R = CreateDefaultSubobject<UBoxComponent>(TEXT("Hand_R"));
	Hand_R->SetupAttachment(GetMesh(), FName("hand_r"));
	Hand_R->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("hand_r"), Hand_R);

	Spine_03 = CreateDefaultSubobject<UBoxComponent>(TEXT("Spine_03"));
	Spine_03->SetupAttachment(GetMesh(), FName("spine_03"));
	Spine_03->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("spine_03"), Spine_03);

	Pelvis = CreateDefaultSubobject<UBoxComponent>(TEXT("Pelvis"));
	Pelvis->SetupAttachment(GetMesh(), FName("pelvis"));
	Pelvis->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("pelvis"), Pelvis);

	Thigh_L = CreateDefaultSubobject<UBoxComponent>(TEXT("Thigh_L"));
	Thigh_L->SetupAttachment(GetMesh(), FName("thigh_l"));
	Thigh_L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("thigh_l"), Thigh_L);

	Thigh_R = CreateDefaultSubobject<UBoxComponent>(TEXT("Thigh_R"));
	Thigh_R->SetupAttachment(GetMesh(), FName("thigh_r"));
	Thigh_R->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("thigh_r"), Thigh_R);

	Calf_L = CreateDefaultSubobject<UBoxComponent>(TEXT("Calf_L"));
	Calf_L->SetupAttachment(GetMesh(), FName("calf_l"));
	Calf_L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("calf_l"), Calf_L);

	Calf_R = CreateDefaultSubobject<UBoxComponent>(TEXT("Calf_R"));
	Calf_R->SetupAttachment(GetMesh(), FName("calf_r"));
	Calf_R->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("calf_r"), Calf_R);

	Foot_L = CreateDefaultSubobject<UBoxComponent>(TEXT("Foot_L"));
	Foot_L->SetupAttachment(GetMesh(), FName("foot_l"));
	Foot_L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("foot_l"), Foot_L);

	Foot_R = CreateDefaultSubobject<UBoxComponent>(TEXT("Foot_R"));
	Foot_R->SetupAttachment(GetMesh(), FName("foot_r"));
	Foot_R->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitCollisionBoxes.Add(FName("foot_r"), Foot_R);
}


