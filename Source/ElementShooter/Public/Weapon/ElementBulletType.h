#pragma once

UENUM(BlueprintType)
enum class EElementDamageType : uint8
{
	EEDT_NONE UMETA(DisplayName = "None"),
	EEDT_FIRE UMETA(DisplayName = "Fire"),
	EEDT_ELECTRIC UMETA(DisplayName = "Electirc"),
	EEDT_ICE UMETA(DisplayName = "Ice"),
	EEDT_WATER UMETA(DisplayName = "Water")
};
