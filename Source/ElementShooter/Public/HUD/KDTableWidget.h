
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KDTableWidget.generated.h"


class UKDTextEntryWidget;
class UVerticalBox;

struct FKDTableRow
{
	FString PlayerName;
	uint32 Kills = 0;
	uint32 Deaths = 0;
};

UCLASS()
class ELEMENTSHOOTER_API UKDTableWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	
	void RefreshTable(TArray<FKDTableRow> Rows);
	
	UPROPERTY(meta = (BindWidget))
	UVerticalBox* NameColumn;
		
	UPROPERTY(meta = (BindWidget))
	UVerticalBox* KillColumn;
		
	UPROPERTY(meta = (BindWidget))
	UVerticalBox* DeathColumn;
	
	UPROPERTY(EditDefaultsOnly, Category="KD Table")
	TSubclassOf<UKDTextEntryWidget> NameEntryClass;
		
	UPROPERTY(EditDefaultsOnly, Category="KD Table")
	TSubclassOf<UKDTextEntryWidget> KillEntryClass;
		
	UPROPERTY(EditDefaultsOnly, Category="KD Table")
	TSubclassOf<UKDTextEntryWidget> DeathEntryClass;
};
