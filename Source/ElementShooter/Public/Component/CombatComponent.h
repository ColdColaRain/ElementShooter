// HANDLE ALL COMBAT RELATED FUNCTIONS
// DO NOT SPAM ON THE LUMINE FILE


#pragma once

#include "CoreMinimal.h"
#include "Character/CombatState.h"
#include "Components/ActorComponent.h"
#include "HUD/LumineHUD.h"
#include "Weapon/Shotgun.h"
#include "CombatComponent.generated.h"

#define TRACE_LENGTH 80000.f

class ABombPlanter;
class UNiagaraSystem;
class UNiagaraComponent;
class ALumineHUD;
class ALuminePlayerController;
class AWeapon;

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class ELEMENTSHOOTER_API UCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
		
	friend class ALumine; 
	
	UCombatComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	
	void EquipWeapon(AWeapon* WeaponToEquip);
	void DropWeapon();
	void SetAiming(bool bSetAiming);

	/**
	 * 当前"正常"移动速度（不含元素减速）：瞄准中是 AimWalkSpeed，否则 BaseWalkSpeed。
	 * 作为减速的还原基准，供元素组件调用，避免各处手算不一致。
	 */
	float GetNormalMaxWalkSpeed() const;

	/** 每帧检测枪口遮挡状态的边沿：拉出墙补开镜、贴回墙收镜，同步狙击镜 HUD。 */
	void UpdateSniperScopeForMuzzle();

	void FireButtonPressed(bool bPressed);
	void TraceUnderCrosshairs(FHitResult& TraceHitResult);
	void SetHUDCrosshairs(float DeltaTime);
	void InterpFOV(float DeltaTime);
	bool IsMuzzleBlocked();
	void AddRecoil();
	bool CanFire();
	void UpdateWeaponHUD(float Opacity);
	void Fire();
	void LocalFire(const FVector_NetQuantize& TraceHitTarget);
	void StartFireTimer();
	void FireTimerFinished();
	void Reload();
	void HandleReload();
	void SetCombatState(ECombatState NewState);
	int32 AmountToReload();
	void PlantBomb(ABombPlanter* BombPlanter);
	void DefuseBomb(ABombPlanter* BombPlanter);
	void BombPlantTimerFinished();
	void DefuseBombTimerFinished();
	void InterruptBombAction();
	
	void SpawnWeapon(EWeaponType WeaponType);
	
	
	FORCEINLINE ECombatState GetCombatState() const {return CombatState;}

	/** 霰弹枪逐发装弹：由 ReloadShotgunShell Notify 在每个装弹帧调用（所有机器触发，内部做权威过滤）。 */
	void ReloadOneShell();

	/** 换弹收尾（服务器权威）：清 CombatState → 复制让客户端停蒙太奇，服务器本地显式停。幂等。 */
	void FinishReload();
	
	UFUNCTION(Server, Reliable)
	void Server_InterruptBombAction();
	
	UFUNCTION(Server, Reliable) // Server RPC using macro
	void Server_SetAiming(bool bSetAiming);
	
	// Remind you again:
	// This is a Server RPC, if you call on the server, it will only execute on the server.
	// If you call on the client, it will execute only on the server as well.
	UFUNCTION(Server, Reliable)
	void Server_Fire(const FVector_NetQuantize& TraceHitTarget);
	
	// NetMulticast RPC:
	// If called from the server, it will run on server and all clients - RUN EVERYWHERE
	// This is often called from the server, to tell all clients to execute a set of particular instructions.
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Fire(const FVector_NetQuantize& TraceHitTarget);

	/**
	 * 霰弹枪专用组播开火：携带服务器裁决好的每颗弹丸命中结果。
	 * 各端只按这份数据播放表现，不再各自随机散射与 Trace。
	 */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_ShotgunFire(const TArray<FShotgunPelletHit>& PelletHits);

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayWeaponDrawSound(AWeapon* WeaponToPlaySound);
	
	UFUNCTION()
	void OnRep_EquippedWeapon();
	
	UFUNCTION()
	void OnRep_CombatState();
	
	UFUNCTION(Server, Reliable)
	void Server_Reload();
	
	// 服务器把这个变量同步发给客户端，并且当这次同步的值和客户端本地旧值不一样，客户端自动跑 OnRep
	UPROPERTY(Replicated, VisibleAnywhere, ReplicatedUsing = OnRep_EquippedWeapon)
	AWeapon* EquippedWeapon;
	
protected:

private:
	
	UPROPERTY()
	ALumine* Character;
	
	UPROPERTY()
	ALuminePlayerController* Controller;
	
	UPROPERTY()
	ALumineHUD* HUD;
	
	UPROPERTY(Replicated, VisibleAnywhere)
	bool bIsAiming;

	/** 上一帧枪口是否被遮挡（本地表现用，不复制），仅用于检测 blocked→clear 的边沿 */
	bool bWasMuzzleBlocked = false;

	bool bFireButtonPressed;
	
	UPROPERTY(EditAnywhere)
	float BaseWalkSpeed = 450.f;
	
	UPROPERTY(EditAnywhere)
	float AimWalkSpeed = 250.f;
	
	FVector HitTarget;
	
	// Aiming and FOV
	
	// FOV when not aiming, set to camera's FOV at begin play.
	float DefaultFOV;
	
	UPROPERTY(EditAnywhere, Category="Combat")
	float ZoomedFOV = 30.f;
	
	UPROPERTY(EditAnywhere, Category="Combat")
	float ZoomedInterpSpeed = 20.f;
	
	float CurrentFOV;
	
	// HUD and Crosshairs
	float CrosshairVelocityFactor;
	float CrosshairInAirFactor;
	float CrosshairAimFactor;
	float CrosshairShootFactor;
	FHUDPackage HUDPackage;
	
	// Automatic fire
	FTimerHandle FireTimerHandle;
	bool bCanFire = true;
	float ScaAng = 0.f;
	
	FRotator RecoilOffset;
	FRotator CameraLocalRecoilOffset;
	
	// Combat State
	UPROPERTY(ReplicatedUsing=OnRep_CombatState)
	ECombatState CombatState = ECombatState::ECS_Unoccupied;
	
	// HeadShot Camera Offset
	FRotator VisualHeadShotOffset;
	
	// Bomb Plant & Defuse Timer
	FTimerHandle BombPlantTimer;
	FTimerHandle DefuseBombTimer;
	float PlantBombTime = 5.f;
	float DefuseBombTime = 10.f;
	// WeakPtr：天然的对象观察者，不保活，只负责观察。
	TWeakObjectPtr<ABombPlanter> ActiveBombPlanter;

	// 把当前炸弹操作状态同步到本地控制器 HUD。
	// 服务器（含 Listen Server 主机）在起 Timer / 结束 / 打断时主动调用；
	// 客户端由 OnRep_CombatState 调用。内部用 IsLocallyControlled 保证只显示给操作者。
	void SyncBombHUD();
	
	// Spawn Weapon related.
	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	TMap<EWeaponType, TSubclassOf<AWeapon>> SpawnWeaponMap;
	
};
