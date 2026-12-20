// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CombatState.h"
#include "LumineTurnningInPlaceType.h"
#include "Components/TimelineComponent.h"
#include "GameFramework/Character.h"
#include "Interface/InteractCrosshairInterface.h"
#include "PlayerState/Team.h"
#include "Weapon/ElementBulletType.h"
#include "Lumine.generated.h"

class UEconomyManagementComponent;
class ABombPlanter;
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLeftMatch);

class ULumineGameInstance;
class ULagCompensationComponent;
class UBoxComponent;
class ALuminePlayerState;
class FOnTimelineFloat;
class UTimelineComponent;
class ALuminePlayerController;
class UCombatComponent;
class UElementAttachComponent;
class AWeapon;
class UWidgetComponent;
struct FInputActionValue;
class UInputAction;
class UInputMappingContext;
class UCameraComponent;
class USpringArmComponent;


UCLASS()
class ELEMENTSHOOTER_API ALumine : public ACharacter, public IInteractCrosshairInterface
{
	GENERATED_BODY()

public:
	ALumine();
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;	
	virtual void NotifyControllerChanged() override;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnRep_ReplicatedMovement() override;

	// 相机视角旋转：本地玩家用真实 ControlRotation，模拟代理（被观战者）用服务器复制下来的旋转。
	// SpringArm 的 bUsePawnControlRotation 会走这里；不重写的话观战者端 Controller 为空，
	// 会回退到 GetActorRotation()（只有 Yaw、Pitch 恒为 0），导致观战相机朝向/俯仰不对。
	virtual FRotator GetViewRotation() const override;
	
	void SetOverlappingWeapon(AWeapon* Weapon);
	AWeapon* GetEquippedWeapon();
	bool bIsMuzzleBlocked();
	FVector GetHitTarget() const;
	ECombatState GetCombatState() const;
	void SetOverlappingBombPlanter(ABombPlanter* BombPlanter);
	
	// Getter functions to get some properties from the combat component
	bool bIsWeaponEquipped();
	bool bIsWeaponAiming();

	void AimOffset(float DeltaTime);
	void SetAO_Pitch();
	void SimProxiesTurn();
	void TurnInPlace(float DeltaTime);
	void HideCameraWhenClose();
	void UpdateHUDHealth();
	void PlayRandomMontageSection(UAnimMontage* Montage);
	// bPlayerLeftMatch 默认 false：被击杀走这里（留场等回合重生）；离开比赛显式传 true。
	void Eliminated(bool bPlayerLeftMatch = false);
	void InitializeHUD();
	void InitializeTeam();
	// 把拥有者（PlayerState 对应玩家）的 SteamName 写到头顶 OverheadWidget 上，并按"仅同队可见"控制显隐。
	// 事件驱动（不在 Tick 中）：由本机 PC 在开局/回合切换/分队/重生/淘汰等时机调用 RefreshAllOverheadWidgets
	// 统一刷新；LocalTeam 由调用方传入（本机 PC 自己的 PlayerState.Team，无需每个角色遍历世界）。
	// Widget/PlayerState 未就绪时自动跳过，名字变化才 SetText，显隐变化才切换。
	void UpdateOverheadWidget(ETeam LocalTeam);
	// 被淘汰/换回合时立刻隐藏头顶 Widget（旧 Pawn 即将销毁，不等下一次事件刷新）。
	void HideOverheadWidget();
	void SetOverlayOutlineEnable(bool bEnable);
	void SetUpHitBoxes();
	bool IsPointInHeadShotBox(const FVector& WorldPoint) const;
	void PlayHeadShotEffects(FVector HitLocation);
	void SetTeamColor(ETeam InTeam);
	void ResetHealthForNewRound();
	bool CheckIsDealingWithBomb();
	bool CanInteractWithBombPlanter(ABombPlanter* Planter) const;
	// 服务器权威入口：由 GameMode::PlayerEliminated 在非友伤击杀时调用，递增本命连杀数后下发。
	void AttackerPlayEliminationSound();

	// 下发到攻击者本机播放 2D 连杀音效：只有拥有该 Pawn 的客户端会执行，
	// 因此每个玩家只听到自己的连杀音效（Listen Server 主机与远程客户端一致）。
	UFUNCTION(Client, Reliable)
	void Client_PlayEliminationSound(int32 KillStreak);

	UFUNCTION()
	void Receive_PointDamage(AActor* DamagedActor, float Damage, AController* InstigatedBy, FVector HitLocation, 
		UPrimitiveComponent* FHitComponent, FName BoneName, FVector ShotFromDirection, const UDamageType* DamageType, 
		AActor* DamageCauser);


	void PlayFireMontage(); 
	void PlayHitReactMontage(); 
	void PlayEliminatedMontage();
	void PlayReloadMontage();
	/** 停掉换弹蒙太奇（blend out）。只作用于 ReloadMontage，不误伤开火/淘汰蒙太奇。收尾与打断共用。 */
	void StopReloadMontage();
	void PlayPlantBombFX();
	void StopPlantBombFX();
	void PlayDefuseBombFX();
	void StopDefuseBombFX();
	

	FORCEINLINE float GetAO_Yaw() const {return AO_Yaw;}
	FORCEINLINE float GetAO_Pitch() const {return AO_Pitch;}
	FORCEINLINE ETurningInPlace GetTurningState() const {return TurningInPlace;}
	FORCEINLINE UCombatComponent* GetCombatComponent() const {return CombatComponent;}
	FORCEINLINE UElementAttachComponent* GetElementAttachComponent() const {return ElementAttachComponent;}
	FORCEINLINE ULagCompensationComponent* GetLagCompensationComponent() const {return LagCompensationComponent;}
	FORCEINLINE UEconomyManagementComponent* GetEcoManaComponent() const {return EcoManaComponent;}
	FORCEINLINE UCameraComponent* GetFollowCamera() const {return Camera;}
	FORCEINLINE USpringArmComponent* GetSpringArm() const {return CameraBoom;}
	FORCEINLINE bool bWantToJump() const {return bWantsToJump;}
	FORCEINLINE bool bRootBoneRotate() const {return bRotateRootBone;}
	FORCEINLINE bool bEliminated() const {return bIsEliminated;}
	// 供观战 HUD 读取目标血量（复制字段，观战者客户端可读）。
	FORCEINLINE float GetCurrentHealth() const {return CurrentHealth;}
	FORCEINLINE float GetMaxHealth() const {return MaxHealth;}
	FORCEINLINE void bAllowPlantBomb(bool bIsAllowed) {bIsAbleToDealBomb = bIsAllowed;}

	// 本地客户端点退出按钮调用：向服务器请求把自己 Eliminate（携带"离开比赛"语义）。
	// 必须由本地控制端发起；服务器收到后走 GameMode::PlayerLeftMatch。
	void LeaveMatch();
	
	UPROPERTY()
	FOnLeftMatch OnLeftMatch;
	
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_Hit();

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Eliminated(bool bPlayerLeftMatch);
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_BroadcastElimination(ALuminePlayerState* AttackerState, ALuminePlayerState* VictimState);
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlantBombBroadcast();
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_DefuseBombBroadcast();
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_InterruptPlantingBroadcast();
	
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_InterruptDefusingBroadcast();
	
	UPROPERTY()
	TMap<FName, UBoxComponent*> HitCollisionBoxes;
	
protected:
	
private:
	
	// Lock some of the inputs when in particular states(such as WarmUpState)
	bool bIsInputLocked() const;

	// 回调函数
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void Jump_Action(const FInputActionValue& Value);
	void Equip_Action(const FInputActionValue& Value);
	void Drop_Action(const FInputActionValue& Value);
	void Reload_Action(const FInputActionValue& Value);
	void CheckKDTable_Action(const FInputActionValue& Value);
	void ShowPurchaseBoard_Action(const FInputActionValue& Value);
	void Crouch_Press(const FInputActionValue& Value);
	void Crouch_Release(const FInputActionValue& Value);
	void Aim_Press(const FInputActionValue& Value);
	void Aim_Release(const FInputActionValue& Value);
	void Fire_Press(const FInputActionValue& Value);
	void Fire_Release(const FInputActionValue& Value);
	void ShowMouseCursor_Press(const FInputActionValue& Value);
	void ShowMouseCursor_Release(const FInputActionValue& Value);
	void SpectateNext_Action(const FInputActionValue& Value);
	
	UFUNCTION()
	void OnRep_OverlappingWeapon(AWeapon* LastWeapon);
	
	UFUNCTION()
	void OnRep_CurrentHealth();

	// Server RPCs(Remote Procedural Calls): call this function on the client and execute on the server.
	// Reliable: Guaranteed to be executed; Unreliable: Packets can be potentially dropped.
	UFUNCTION(Server, Reliable)
	void Server_EquipButtonPressed();

	UFUNCTION(Server, Reliable)
	void Server_Drop_Action();
	
	UFUNCTION(Server, Reliable)
	void Server_LeaveMatch();
		
	UFUNCTION()
	void JumpRestart();
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputMappingContext* DefaultMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* MoveAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* LookAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* JumpAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* EquipAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* CrouchAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* AimAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* FireAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* DropAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* ReloadAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* CheckKDTableAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* ShowMouseCursorAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* ShowPurchaseBoardAction;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* SpectateNextAction;
	
	UPROPERTY(VisibleAnywhere)
	USpringArmComponent* CameraBoom;
	
	UPROPERTY(VisibleAnywhere)
	UCameraComponent* Camera;
	
	// Exposing the variable to the blueprint
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (AllowPrivateAccess))
	UWidgetComponent* OverheadWidget;

	// 已写到 OverheadWidget 上的名字缓存，避免每帧重复 SetText。
	FString CachedOverheadSteamName;

	// 头顶名字当前显隐状态缓存（仅同队可见），避免每帧重复 SetVisibility。
	bool bOverheadWidgetShown = false;
	
	// function will be called when the weapon replicates to that client
	UPROPERTY(VisibleAnywhere, ReplicatedUsing = OnRep_OverlappingWeapon, Category = "Weapon")
	AWeapon* OverlappingWeapon;

	UPROPERTY(VisibleAnywhere)
	UCombatComponent* CombatComponent;
	
	UPROPERTY(VisibleAnywhere)
	UElementAttachComponent* ElementAttachComponent;
	
	UPROPERTY(EditAnywhere)
	UEconomyManagementComponent* EcoManaComponent;
	
	UPROPERTY(VisibleAnywhere)
	ULagCompensationComponent* LagCompensationComponent;
	
	UPROPERTY(EditAnywhere, Category="Combat")
	UAnimMontage* FireWeaponMontage;
	
	UPROPERTY(EditAnywhere, Category="Combat")
	UAnimMontage* HitReactMontage;
	
	UPROPERTY(EditAnywhere, Category="Combat")
	UAnimMontage* EliminatedMontage;
	
	UPROPERTY(EditAnywhere, Category="Combat")
	UAnimMontage* ReloadMontage;
	
	UPROPERTY(EditAnywhere, Category="Combat")
	UAnimMontage* PlantBombMontage;
	
	UPROPERTY(EditAnywhere, Category="Combat")
	UAnimMontage* DefuseBombMontage;
	
	UPROPERTY(EditAnywhere, Category = "Combat")
	USoundBase* HeadShotSound;
	
	UPROPERTY(EditAnywhere, Category = "Combat")
	TMap<int32, USoundBase*> EliminationSound;

	// 本条命内的连续击杀数，用于连杀音效（EliminationSound 以 1/2/3 为 key）。
	// 阵亡重生会销毁旧 Pawn 并生成新 Pawn（GameMode::RequestRespawn），
	// 因此这个 Pawn 成员会随重生自然清零；PlayerState.Kills 是整局总击杀数，不能用于连杀判定。
	int32 ConsecutiveKillsInLife = 0;

	UPROPERTY(EditAnywhere, Category = "Combat")
	FRotator HeadShotOffset = FRotator(5.f, 0.f, 0.f);
	
	UPROPERTY(EditAnywhere)
	float CameraThreshold = 200.f;
	
	float AO_Yaw;
	float InterpAO_Yaw;
	float AO_Pitch;
	FRotator StartingAimRotation;
	
	ETurningInPlace TurningInPlace;
	
	FTimerHandle JumpTimerHandle;
	bool bAbleJumpAgain = true;
	bool bWantsToJump = false;
	bool bRotateRootBone = false;
	
	float TurnThreshold = 0.5f;
	FRotator ProxyRotationLastFrame;
	FRotator ProxyRotation;
	float ProxyYaw;
	float MovementReplicationRefreshTime;

	// Player health related
	UPROPERTY(EditAnywhere, Category="Player Health")
	float MaxHealth = 100.f;
	
	UPROPERTY(VisibleAnywhere, ReplicatedUsing=OnRep_CurrentHealth, Category="Player Health")
	float CurrentHealth = 100.f;
	
	bool bIsEliminated = false;
	FTimerHandle EliminatedTimer;
	
	bool bLeftMatch = false;
	

	UPROPERTY(EditDefaultsOnly)
	float RespawnDelay = 3.f;
	
	UPROPERTY()
	ALuminePlayerController* LuminePlayerController;

	// 缓存 GameInstance 指针：Look 是高频回调，读灵敏度不每次 Cast，
	// 但每次都从指针读最新值，保证菜单里拖滑块能实时生效。
	UPROPERTY()
	ULumineGameInstance* CachedGameInstance;
	
	// Dissolve Effect
	FOnTimelineFloat DissolveTrack;
	
	UPROPERTY(VisibleAnywhere)
	UTimelineComponent* DissolveTimeline;
	
	UFUNCTION()
	void UpdateDissolveMaterial(float DissolveValue);
	
	void StartDissolve();
	
	UPROPERTY(EditAnywhere, Category="Lumine Dissolve")
	UCurveFloat* DissolveCurve;
	
	// Dynamic instance able to change at runtime.
	UPROPERTY()
	UMaterialInstanceDynamic* DynamicDissolveMaterialInstance_Slot1;
	
	UPROPERTY()
	UMaterialInstanceDynamic* DynamicDissolveMaterialInstance_Slot1_Red;
	
	UPROPERTY()
	UMaterialInstanceDynamic* DynamicDissolveMaterialInstance_Slot2;
	
	UPROPERTY()
	UMaterialInstanceDynamic* DynamicDissolveMaterialInstance_Slot3;
	
	UPROPERTY()
	UMaterialInstanceDynamic* DynamicDissolveMaterialInstance_Slot4;
	
	UPROPERTY(EditAnywhere, Category="Lumine Dissolve")
	UMaterialInstance* DissolveMaterialInstance_Slot1;
	
	UPROPERTY(EditAnywhere, Category="Lumine Dissolve")
	UMaterialInstance* DissolveMaterialInstance_Slot1_Red;
	
	UPROPERTY(EditAnywhere, Category="Lumine Dissolve")
	UMaterialInstance* DissolveMaterialInstance_Slot2;
	
	UPROPERTY(EditAnywhere, Category="Lumine Dissolve")
	UMaterialInstance* DissolveMaterialInstance_Slot3;
	
	UPROPERTY(EditAnywhere, Category="Lumine Dissolve")
	UMaterialInstance* DissolveMaterialInstance_Slot4;
	
	UPROPERTY(EditAnywhere)
	UMaterialInstance* RedOutfitMaterial;
	
	ETeam LastAppliedTeamColor = ETeam::ET_MAX;
	

	UPROPERTY()
	ALuminePlayerState* LuminePlayerState;
	
	// Outline related（仅保留默认高亮轮廓；元素轮廓已迁到 ElementAttachComponent）
	UPROPERTY(EditAnywhere, Category="Outline Material")
	UMaterialInterface* OverlayOutlineMaterial;
	
	// Bomb Plant Related.
	bool bIsAbleToDealBomb = false;
	
	UPROPERTY()
	ABombPlanter* OverlappingBombPlanter;
	
	// 不要用UPROPERTY保活！强引用会保活这个对象，它就无法被GC回收，
	// 造成播放完成之后不被GC清理，出现内存泄露的问题。
	TWeakObjectPtr<UAudioComponent> PlantBombSoundComponent;
	
	TWeakObjectPtr<UAudioComponent> DefuseBombSoundComponent;

	// 本地玩家每帧同步 BombPlanter 的 Widget/Outline，仅在显示状态变化时写入。
	// MatchState 切换不会重新触发 Overlap，靠 Tick 才能及时刷新提示。
	void UpdateBombPlanterPrompt();
	bool bBombPromptShown = false;
	// 记住上一次显示提示的箱子：EndOverlap 会把 OverlappingBombPlanter 置空，
	// 隐藏时要靠这个缓存指针才能找到刚才那个 Widget/Outline。
	TWeakObjectPtr<ABombPlanter> LastPromptBombPlanter;
	
	// 被击杀后延迟进入观战的缓冲 Timer：先播完死亡/溶解表现，3s 后再切入队友视角。
	FTimerHandle SpectateEnterTimer;
	void OnSpectateEnterTimerFinished();

	// 服务器权威视角旋转：观战者客户端上被观战者是模拟代理、Controller 为空，
	// SpringArm 的 bUsePawnControlRotation 需要它才能拿到正确的 Yaw/Pitch。
	UPROPERTY(Replicated)
	FRotator ReplicatedViewRotation;
	
	/*Hit Boxes Components */
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Head;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Clavicle_L;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Clavicle_R;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* UpperArm_L;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* UpperArm_R;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* LowerArm_L;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* LowerArm_R;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Hand_L;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Hand_R;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Spine_03;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Pelvis;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Thigh_L;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Thigh_R;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Calf_L;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Calf_R;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Foot_L;
	
	UPROPERTY(EditAnywhere, Category="Hit Boxes")
	UBoxComponent* Foot_R;

};
