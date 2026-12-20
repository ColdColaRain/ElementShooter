
#include "HUD/KDTableWidget.h"

#include "Components/VerticalBox.h"
#include "HUD/KDTextEntryWidget.h"

void UKDTableWidget::RefreshTable(TArray<FKDTableRow> Rows)
{
	if (!IsValid(NameColumn) || !IsValid(KillColumn) || !IsValid(DeathColumn)) return;
	if (!IsValid(NameEntryClass) || !IsValid(KillEntryClass) || !IsValid(DeathEntryClass)) return;
	
	NameColumn->ClearChildren();
	KillColumn->ClearChildren();
	DeathColumn->ClearChildren();
	
	// 遍历数组中的结构体数据，逐个写入子集的Widget。
	for (const FKDTableRow& EntryInRow : Rows)
	{
		if (UKDTextEntryWidget* Entry = CreateWidget<UKDTextEntryWidget>(this, NameEntryClass))
		{
			Entry->SetValue(EntryInRow.PlayerName);
			NameColumn->AddChild(Entry);
		}
		if (UKDTextEntryWidget* Entry = CreateWidget<UKDTextEntryWidget>(this, KillEntryClass))
		{
			Entry->SetValue(FString::FromInt(EntryInRow.Kills));
			KillColumn->AddChild(Entry);
		}
		if (UKDTextEntryWidget* Entry = CreateWidget<UKDTextEntryWidget>(this, DeathEntryClass))
		{
			Entry->SetValue(FString::FromInt(EntryInRow.Deaths));
			DeathColumn->AddChild(Entry); 
		}
	}
}
