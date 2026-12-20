
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Weapon/WeaponType.h"
#include "EconomyManagementComponent.generated.h"


class ALumine;

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class ELEMENTSHOOTER_API UEconomyManagementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	friend ALumine;
	
	UEconomyManagementComponent();
	
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	
	void AddValue(int32 InValue);
	void MinusValue(int32 InValue);
	void SetValue(int32 TargetValue);
	
	void OnNewMatchStarted();

	// 新 Pawn 的初始保底资金（OnNewMatchStarted 用）。
	UPROPERTY(EditAnywhere, Category = "Economy")
	int32 MinStartValue = 400;

	FORCEINLINE int32 GetCurrentValue() const { return CurrentValue; }

	UFUNCTION()
	void OnRep_CurrentValue();
	
	UFUNCTION(Server, Reliable)
	void Server_PurchaseWeapon(EWeaponType WeaponType);

	// 把当前资金推给本地控制者的 HUD（常驻 CurrentValueText）。
	// 服务器改值后主动调（Listen Server 主机不跑 OnRep），客户端走 OnRep_CurrentValue 调。
	void SyncCurrentValueHUD();
	
	UPROPERTY(EditAnywhere, Category = "Weapon Value")
	TMap<EWeaponType, int32> WeaponValue;
		
	UPROPERTY(ReplicatedUsing = OnRep_CurrentValue)
	int32 CurrentValue = 0;
	
protected:

private:

	// 服务器权威判定：客户端改值只改本地副本，最终会被复制覆盖，直接屏蔽。
	bool HasAuthority() const;

	UPROPERTY()
	ALumine* Character;
	
};
