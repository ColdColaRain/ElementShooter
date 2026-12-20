#pragma once

UENUM(BlueprintType)
enum class ECombatState : uint8
{
	ECS_Unoccupied UMETA(DisplayName = "Unoccupied"),
	ECS_Reloading UMETA(DisplayName = "Reloading"),
	ECS_BombPlanting UMETA(DisplayName = "Bomb Planting"),
	ECS_BombDefusing UMETA(DisplayName = "Bomb Defusing"),
	
	ECS_MAX UMETA(DisplayName = "Default Max")
};