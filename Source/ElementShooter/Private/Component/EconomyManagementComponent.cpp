
#include "Component/EconomyManagementComponent.h"

#include "Character/Lumine.h"
#include "Component/CombatComponent.h"
#include "PlayerController/LuminePlayerController.h"
#include "Net/UnrealNetwork.h"


UEconomyManagementComponent::UEconomyManagementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	WeaponValue.Add(EWeaponType::EWT_Rifle, 500);
	WeaponValue.Add(EWeaponType::EWT_SMG, 400);
	WeaponValue.Add(EWeaponType::EWT_Shotgun, 550);
	WeaponValue.Add(EWeaponType::EWT_SniperRifle, 900);
	WeaponValue.Add(EWeaponType::EWT_Pistol, 100);
	WeaponValue.Add(EWeaponType::EWT_Revolver, 200);
	
}


void UEconomyManagementComponent::BeginPlay()
{
	Super::BeginPlay();
	
	OnNewMatchStarted();
}


void UEconomyManagementComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                                FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

}

void UEconomyManagementComponent::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME(UEconomyManagementComponent, CurrentValue);
}

bool UEconomyManagementComponent::HasAuthority() const
{
	const AActor* Owner = GetOwner();
	return IsValid(Owner) && Owner->HasAuthority();
}

void UEconomyManagementComponent::AddValue(int32 InValue)
{
	// 资金只在服务器结算，客户端改值只会造成本地不同步（最终也会被复制覆盖）。
	if (!HasAuthority()) return;

	CurrentValue = FMath::Clamp(CurrentValue + InValue, 0, 1600);
	SyncCurrentValueHUD();
}

void UEconomyManagementComponent::MinusValue(int32 InValue)
{
	if (!HasAuthority()) return;

	CurrentValue = FMath::Clamp(CurrentValue - InValue, 0, 1600);
	SyncCurrentValueHUD();
}

void UEconomyManagementComponent::SetValue(int32 TargetValue)
{
	// Only run on the SERVER.
	if (!HasAuthority()) return;
	
	CurrentValue = FMath::Clamp(TargetValue, 0, 1600);
	SyncCurrentValueHUD();
}

void UEconomyManagementComponent::OnNewMatchStarted()
{
	// 兜底机制函数：新角色（首次开局 / 重生）最低都要给予 400 资金。
	// 跨回合的真实结余由 GameMode::RequestRespawn 在销毁旧角色前迁移过来，
	// 所以这里只是"新 Pawn 的初始保底"，不会把跨回合攒下的钱吃掉。
	CurrentValue = FMath::Max(CurrentValue, MinStartValue);
	SyncCurrentValueHUD();
}

void UEconomyManagementComponent::OnRep_CurrentValue()
{
	// 客户端收到复制值后刷新自己的 HUD。
	// Listen Server 主机不跑 OnRep，由服务器改值函数里的 SyncCurrentValueHUD 主动覆盖。
	SyncCurrentValueHUD();
}

void UEconomyManagementComponent::Server_PurchaseWeapon_Implementation(EWeaponType WeaponType)
{
	// Only Run on the SERVER.
	
	// 有钱，就能购买。
	// 必须用 Find：TMap::operator[] 在键不存在时会插入默认值 0，等于白送一把枪。
	const int32* FoundValue = WeaponValue.Find(WeaponType);
	if (!FoundValue) return;
	const int32 WpnValue = *FoundValue;
	if (CurrentValue < WpnValue) return;
	
	// 1. 扣款。
	MinusValue(WpnValue);
	
	// 2. 发枪。
	if (IsValid(Character) && IsValid(Character->GetCombatComponent()))
	{
		Character->GetCombatComponent()->SpawnWeapon(WeaponType);
	}
}

void UEconomyManagementComponent::SyncCurrentValueHUD()
{
	// 资金是"自己的"私有数据，只推给拥有该组件的本地控制者，避免给别人显示自己的钱。
	if (!IsValid(Character) || !Character->IsLocallyControlled()) return;

	ALuminePlayerController* PC = Cast<ALuminePlayerController>(Character->GetController());
	if (!IsValid(PC)) return;

	PC->SetHUDCurrentValue(CurrentValue);
}

