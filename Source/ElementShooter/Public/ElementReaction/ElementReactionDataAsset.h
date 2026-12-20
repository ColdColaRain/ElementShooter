
#pragma once

#include "CoreMinimal.h"
#include "ElementReactionProperties.h"
#include "Engine/DataAsset.h"
#include "Weapon/ElementBulletType.h"
#include "ElementReactionDataAsset.generated.h"


USTRUCT(BlueprintType)
struct FElementReactionRow
{
	GENERATED_BODY()
		
	UPROPERTY(EditAnywhere)
	EElementDamageType ElementA = EElementDamageType::EEDT_NONE;
		
	UPROPERTY(EditAnywhere)
	EElementDamageType ElementB = EElementDamageType::EEDT_NONE;
		
	UPROPERTY(EditAnywhere)
	FElementReactionDefinition ElementReactionDefinition;
};

UCLASS()
class ELEMENTSHOOTER_API UElementReactionDataAsset : public UDataAsset
{
	GENERATED_BODY()
	
public:
	
	virtual void PostLoad() override;
	
#if WITH_EDITOR
	// 编辑器里改 ReactionList 时立即重建缓存，避免"改完表必须重启编辑器"的坑。
	virtual void PostEditChangeProperty(struct FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
	
	FElementReactionDefinition* FindReaction(EElementDamageType Attached, EElementDamageType Incoming);
	
	UPROPERTY(EditAnywhere, Category="Element Reaction")
	TArray<FElementReactionRow> ReactionList;
	
	TMap<uint16, FElementReactionDefinition> ReactionCache;

private:
	/** 从 ReactionList 重建查找缓存。PostLoad 与编辑器改表都会调用，保证唯一构建入口。 */
	void RebuildCache();
	
};
