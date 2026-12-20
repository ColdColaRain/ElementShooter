#pragma once


UENUM()
enum class ELumineMatchState
{
	ELMS_BeforeMatch UMETA(DisplayName="Before Match"),
	
	ELMS_WarmUp UMETA(DisplayName="WarmUp"),
	ELMS_InMatch UMETA(DisplayName="In Match"),
	ELMS_BombPlanted UMETA(DisplayName="Bomb Planted"),
	ELMS_CoolDown UMETA(DisplayName="Cool Down"),
	
	ELMS_MAX UMETA(DisplayName="Max Default")
};