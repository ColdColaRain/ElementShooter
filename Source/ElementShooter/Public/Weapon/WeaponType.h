#pragma once

UENUM(BlueprintType)
enum class EWeaponType : uint8
{
	EWT_Rifle UMETA(DisplayName = "Rifle"),
	EWT_SMG UMETA(DisplayName = "SMG"),
	EWT_SniperRifle UMETA(DisplayName = "Sniper Rifle"),
	EWT_Shotgun UMETA(DisplayName = "Shotgun"),
	EWT_Pistol UMETA(DisplayName = "Pistol"),
	EWT_Revolver UMETA(DisplayName = "Revolver"),
	EWT_MAX UMETA(DisplayName = "Max Default")
};