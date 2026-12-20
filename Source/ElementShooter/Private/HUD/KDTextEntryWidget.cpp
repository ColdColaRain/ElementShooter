
#include "HUD/KDTextEntryWidget.h"

#include "Components/TextBlock.h"

void UKDTextEntryWidget::SetValue(FString Value)
{
	if (!IsValid(ValueText)) return;
	
	ValueText->SetText(FText::FromString(Value));
}
