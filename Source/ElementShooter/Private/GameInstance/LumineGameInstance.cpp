
#include "GameInstance/LumineGameInstance.h"

void ULumineGameInstance::SetLookSensitivity(float InValue)
{
	LookSensitivity = FMath::Clamp(InValue, 0.1f, 3.f);
}
