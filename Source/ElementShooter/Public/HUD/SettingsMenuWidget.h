#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SettingsMenuWidget.generated.h"

class USlider;
class UTextBlock;
class UButton;

UCLASS()
class ELEMENTSHOOTER_API USettingsMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** 打开面板时用 GameInstance 里保存的值回填滑块与文本。 */
	void RefreshFromSettings();

protected:
	virtual void NativeOnInitialized() override;
	
private:
	/** 灵敏度滑块（WBP 中必须放置且命名为 SensitivitySlider）。 */
	UPROPERTY(meta = (BindWidget))
	USlider* SensitivitySlider;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* SensitivityValueText;
	
	UPROPERTY(meta = (BindWidget))
	UButton* CloseButton;

	UFUNCTION()
	void OnSensitivityValueChanged(float Value);

	UFUNCTION()
	void OnCloseButtonClicked();
};
