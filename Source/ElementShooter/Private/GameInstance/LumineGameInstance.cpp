
#include "GameInstance/LumineGameInstance.h"

void ULumineGameInstance::Init()
{
	Super::Init();

	// 显式读一次配置文件，确保滑块打开时拿到的是上次保存的值。
	LoadConfig();

	// 防御：配置里若有非法值（0 / 负数 / 极端值），这里夹回合法区间。
	LookSensitivity = FMath::Clamp(LookSensitivity, 0.1f, 3.f);
}

void ULumineGameInstance::SetLookSensitivity(float InValue)
{
	// 0 会让视角完全不动，负数会反转方向，过大则难以控制，统一钳制。
	LookSensitivity = FMath::Clamp(InValue, 0.1f, 3.f);

	// 立即落盘到 Game.ini，重启游戏仍保留。
	SaveConfig();
}
