
#include "HUD/SettingsMenuWidget.h"

#include "GameInstance/LumineGameInstance.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "HUD/LumineHUD.h"
#include "PlayerController/LuminePlayerController.h"
#include "Engine/GameInstance.h"

void USettingsMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (IsValid(SensitivitySlider))
	{
		// 与 GameInstance::SetLookSensitivity 的钳制范围保持一致。
		SensitivitySlider->SetMinValue(0.1f);
		SensitivitySlider->SetMaxValue(3.f);

		// 先回填已保存值，再绑定委托：避免 SetValue 触发 OnValueChanged 反向写回。
		RefreshFromSettings();
		SensitivitySlider->OnValueChanged.AddDynamic(this, &USettingsMenuWidget::OnSensitivityValueChanged);
	}

	if (IsValid(CloseButton))
	{
		CloseButton->OnClicked.AddDynamic(this, &USettingsMenuWidget::OnCloseButtonClicked);
	}
}

void USettingsMenuWidget::RefreshFromSettings()
{
	float SavedValue = 1.0f;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (const ULumineGameInstance* LumineGI = Cast<ULumineGameInstance>(GI))
		{
			SavedValue = LumineGI->GetLookSensitivity();
		}
	}

	if (IsValid(SensitivitySlider))
	{
		SensitivitySlider->SetValue(SavedValue);
	}
	if (IsValid(SensitivityValueText))
	{
		SensitivityValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), SavedValue)));
	}
}

void USettingsMenuWidget::OnSensitivityValueChanged(float Value)
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (ULumineGameInstance* LumineGI = Cast<ULumineGameInstance>(GI))
		{
			LumineGI->SetLookSensitivity(Value);
		}
	}

	if (IsValid(SensitivityValueText))
	{
		SensitivityValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Value)));
	}
}

void USettingsMenuWidget::OnCloseButtonClicked()
{
	APlayerController* PC = GetOwningPlayer();
	if (!IsValid(PC)) return;

	ALumineHUD* HUD = Cast<ALumineHUD>(PC->GetHUD());
	if (IsValid(HUD))
	{
		HUD->CloseSettingsMenu();
	}
}
