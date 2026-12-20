
#include "ElementReaction/ElementReactionDataAsset.h"
#include "UObject/UnrealType.h"

void UElementReactionDataAsset::PostLoad()
{
	Super::PostLoad();

	// 资产从磁盘加载时重建缓存。
	RebuildCache();
}

#if WITH_EDITOR
void UElementReactionDataAsset::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	// 编辑器里改表后立即重建缓存：否则内存里的实例不会重走 PostLoad，
	// 缓存仍是旧的（甚至空表），导致 FindReaction 一直返回 nullptr。
	RebuildCache();
}
#endif

void UElementReactionDataAsset::RebuildCache()
{
	// 预构建快速查找缓存表：把两个元素归一化排序（小的在前），
	// 让 Fire+Electric 与 Electric+Fire 命中同一个 key。
	ReactionCache.Empty();
	for (const auto& Row : ReactionList)
	{
		uint8 A = static_cast<uint8>(Row.ElementA);
		uint8 B = static_cast<uint8>(Row.ElementB);
		if (A == B) continue;

		if (A > B)
		{
			Swap(A,B);
		}

		uint16 CombinedKey = (static_cast<uint16>(A) << 8) | B;
		ReactionCache.Add(CombinedKey, Row.ElementReactionDefinition);
	}
}

FElementReactionDefinition* UElementReactionDataAsset::FindReaction(EElementDamageType Attached,
	EElementDamageType Incoming)
{
	if (Attached == EElementDamageType::EEDT_NONE || Incoming == EElementDamageType::EEDT_NONE)
	{
		return nullptr;
	}
	if (Attached == Incoming)
	{
		return nullptr;
	}

	uint8 A = static_cast<uint8>(Attached);
	uint8 B = static_cast<uint8>(Incoming);
	if (A > B)
	{
		Swap(A,B);
	}

	uint16 CombinedKey = (static_cast<uint16>(A) << 8) | B;
	return ReactionCache.Find(CombinedKey);
}
