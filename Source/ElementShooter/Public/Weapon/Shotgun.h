
#pragma once

#include "CoreMinimal.h"
#include "Weapon.h"
#include "Shotgun.generated.h"

class ALumine;

/**
 * 单颗弹丸的命中结果。由服务器 Trace 后填充，经 Multicast_ShotgunFire 下发，
 * 各端只按这份数据播放表现（拖尾 / 命中特效），不再各自随机与 Trace。
 */
USTRUCT(BlueprintType)
struct FShotgunPelletHit
{
	GENERATED_BODY()

	/** 弹道终点：命中则为 ImpactPoint，否则为射线终点。用于拖尾 Target。 */
	UPROPERTY()
	FVector_NetQuantize TrailEnd = FVector::ZeroVector;

	/** 命中点，仅 bBlockingHit 为 true 时有效。 */
	UPROPERTY()
	FVector_NetQuantize ImpactPoint = FVector::ZeroVector;

	UPROPERTY()
	bool bBlockingHit = false;

	/** 是否命中角色：决定用血肉特效还是默认特效。 */
	UPROPERTY()
	bool bHitFlesh = false;

	/** 命中的角色，仅 bHitFlesh 为 true 时有效；供本地预测上报 LagComp 计分使用。 */
	UPROPERTY()
	TObjectPtr<ALumine> HitCharacter = nullptr;
};

UCLASS()
class ELEMENTSHOOTER_API AShotgun : public AWeapon
{
	GENERATED_BODY()

public:
	AShotgun();
	virtual void Tick(float DeltaTime) override;

	/**
	 * 服务器权威弹道：计算所有弹丸散射、Trace，返回每颗弹丸的命中结果交给组播下发表现。
	 * @param bApplyDamage 仅"开火者就是服务器本机"（ListenServer 主机）时为 true，
	 *                     此时无网络延迟、直接结算；远程玩家传 false，伤害走 LagComp rewind 计分。
	 */
	TArray<FShotgunPelletHit> ServerTracePellets(const FVector& HitTarget, FVector CharacterSpeed,
		AController* InstigatorController, bool bApplyDamage);

	/**
	 * 本地即时预测。预测端不等服务器 RTT，立即用本地随机散射 + Trace 播放弹道表现。
	 * 返回本次预测的逐颗命中结果，供 CombatComponent 组装 LagComp 计分请求上报服务器。
	 */
	TArray<FShotgunPelletHit> PlayPredictedPelletEffects(const FVector& HitTarget, FVector CharacterSpeed);

	/** 各端按服务器下发的命中结果播放表现，不再自行 Trace / 随机。 */
	void PlayPelletEffects(const TArray<FShotgunPelletHit>& PelletHits);

	/** 供 LagComp 计分读取：单颗弹丸伤害 / 伤害类型。 */
	FORCEINLINE float GetDamage() const { return Damage; }
	FORCEINLINE TSubclassOf<UDamageType> GetDamageTypeClass() const { return DamageTypeClass; }

	// 兜底：普通 Fire 调用（非服务器裁决链路）仍走基类表现，由 CombatComponent 统一分流。
	virtual void Fire(const FVector& HitTarget, FVector CharacterSpeed) override;

protected:
	virtual void BeginPlay() override;

private:

	/**
	 * 弹丸 Trace 核心：本地预测与服务器权威共用同一套随机散射与射线逻辑。
	 * @param bApplyDamage 仅服务器权威链路传 true；本地预测链路必须传 false。
	 */
	TArray<FShotgunPelletHit> TracePellets(const FVector& HitTarget, bool bApplyDamage, AController* InstigatorController);

	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	float Damage = 6.f;

	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	int32 NumberOfPellets = 10;

	UPROPERTY(EditAnywhere, Category="WeaponProperties")
	float ShotgunScatterAngle = 2.5f;

	UPROPERTY(EditAnywhere)
	TSubclassOf<UDamageType> DamageTypeClass;
	UPROPERTY(EditAnywhere, Category="Effects")
	UParticleSystem* RibbonTrail;

	UPROPERTY(EditAnywhere, Category="Effects")
	UNiagaraSystem* ImpactEffect;

	UPROPERTY(EditAnywhere, Category="SFX")
	USoundBase* ImpactSound;

	// On Hit Phy Material
	UPROPERTY(EditAnywhere, Category="Physcis Material")
	UPhysicalMaterial* PM_Flesh;

	UPROPERTY(EditAnywhere, Category="Effects")
	UParticleSystem* FleshImpactEffect;

	UPROPERTY(EditAnywhere, Category="SFX")
	USoundBase* FleshImpactSound;

};
