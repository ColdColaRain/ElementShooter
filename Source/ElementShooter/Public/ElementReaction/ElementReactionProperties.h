#pragma once
#include "Weapon/ElementBulletType.h"
#include "ElementReactionProperties.generated.h"

class UNiagaraSystem;

USTRUCT(BlueprintType)
struct FElementReactionDefinition
{
	GENERATED_BODY()

	// 造成元素爆发后，应该有的伤害加成。
	UPROPERTY(EditAnywhere, Category="Reaction")
	float DamageBonus = 0.f;
	
	// 为0代表没有范围伤害。
	UPROPERTY(EditAnywhere, Category="Reaction")
	float DamageRadius = 0.f;
	
	// 在范围伤害下，按比例衰减伤害。
	UPROPERTY(EditAnywhere, Category="Reaction")
	float RadialBonusDamageFalloff = 0.f;
	
	// 减速的比例。
	UPROPERTY(EditAnywhere, Category="Reaction")
	float SlowPercent = 0.f;
	
	// 减速的时间
	UPROPERTY(EditAnywhere, Category="Reaction")
	float Duration = 0.f;
	
	// 附加范围元素附着
	UPROPERTY(EditAnywhere, Category="Reaction")
	EElementDamageType ApplyRangeElementAttach = EElementDamageType::EEDT_NONE;
	
	// 元素爆发的名字
	UPROPERTY(EditAnywhere, Category="Reaction")
	FString ElementalBurstName;
	
	// 元素爆发所应该播放的Niagara
	// 必须显式初始化：作为 RPC 结构体参数时，未初始化的 UObject 指针会被序列化成野值，
	// 触发日志里的 "VFXToPlay is not initialized properly" / "Forged object" 网络错误。
	UPROPERTY(EditAnywhere, Category="Reaction")
	UNiagaraSystem* VFXToPlay = nullptr;
};
