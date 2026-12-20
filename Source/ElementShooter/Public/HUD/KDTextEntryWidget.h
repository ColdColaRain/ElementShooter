// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KDTextEntryWidget.generated.h"

class UTextBlock;
/**
 * 
 */
UCLASS()
class ELEMENTSHOOTER_API UKDTextEntryWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	
	void SetValue(FString Value);
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* ValueText;
};
