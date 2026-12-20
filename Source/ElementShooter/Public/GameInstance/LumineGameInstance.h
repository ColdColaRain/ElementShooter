#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "LumineGameInstance.generated.h"

/**
 * 跨关卡存活的本地设置载体。
 * GameInstance 在 ServerTravel / 关卡切换时不会被销毁，适合保存鼠标准这类本地设置；
 * UPROPERTY(Config) + SaveConfig() 让设置在重启游戏后仍保留。
 * 每个客户端各读自己进程的 GameInstance，纯本地表现，不复制、不影响服务器。
 */

UCLASS(Config=Game)
class ELEMENTSHOOTER_API ULumineGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;

	/** 视角灵敏度倍率，默认 1.0；范围由 SetLookSensitivity 钳制。 */
	UPROPERTY(Config, EditAnywhere, Category="Settings", meta=(ClampMin="0.1", ClampMax="3.0"))
	float LookSensitivity = 1.0f;

	/** 写入并落盘；带 Clamp，防 0 / 负数 / 极端值。 */
	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetLookSensitivity(float InValue);

	UFUNCTION(BlueprintPure, Category="Settings")
	float GetLookSensitivity() const { return LookSensitivity; }
};
