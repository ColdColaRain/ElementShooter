
#include "HUD/LumineHUD.h"

#include "Components/PanelWidget.h"
#include "Components/VerticalBox.h"
#include "GameFramework/GameStateBase.h"
#include "HUD/CharacterOverlay.h"
#include "HUD/KDTableWidget.h"
#include "HUD/KillFeedEntryWidget.h"
#include "HUD/PurchaseBoardWidget.h"
#include "HUD/SettingsMenuWidget.h"
#include "HUD/SniperScopeWidget.h"
#include "PlayerController/LuminePlayerController.h"
#include "PlayerState/LuminePlayerState.h"

void ALumineHUD::BeginPlay()
{
	Super::BeginPlay();
	
}

void ALumineHUD::AddCharacterOverlay()
{
	APlayerController* PlayerController = GetOwningPlayerController();
	if (!IsValid(PlayerController)) return;
	
	if (!IsValid(SniperScopeWidget) && IsValid(SniperScopeClass))
	{
		SniperScopeWidget = CreateWidget<USniperScopeWidget>(PlayerController, SniperScopeClass);
		if (IsValid(SniperScopeWidget))
		{
			SniperScopeWidget->AddToViewport(-5);
		}
	}

	// 防重复：状态机在 Warmup 和 InProgress 都会调用这里，
	// 若不加判断会重复创建多个 overlay 叠在一起。
	if (IsValid(CharacterOverlay)) return;

	if (!IsValid(CharacterOverlayClass)) return;

	CharacterOverlay = CreateWidget<UCharacterOverlay>(PlayerController, CharacterOverlayClass);
	CharacterOverlay->AddToViewport();

}

void ALumineHUD::SetSniperScope(bool bZoomIn)
{
	if (!IsValid(SniperScopeWidget)) return;

	SniperScopeWidget->PlayScopeSequence(bZoomIn);
}

void ALumineHUD::ResetSniperScope()
{
	if (!IsValid(SniperScopeWidget)) return;

	SniperScopeWidget->ResetScope();
}

void ALumineHUD::AddKillFeedEntry(const FString& AttackerName, const FString& VictimName)
{
	if (!IsValid(CharacterOverlay) || !IsValid(CharacterOverlay->KillFeedBox) || !IsValid(KillFeedEntryClass)) return;

	APlayerController* PlayerController = GetOwningPlayerController();
	if (!IsValid(PlayerController)) return;
	
	UKillFeedEntryWidget* Entry = CreateWidget<UKillFeedEntryWidget>(PlayerController, KillFeedEntryClass);
	if (!IsValid(Entry)) return;

	Entry->InitKillFeedEntry(AttackerName, VictimName);

	// 追加到容器底部：VerticalBox 默认从上往下排，后加的排在最下面，
	// 所以新消息会"插播"在已有消息下方，旧消息依次被顶上去
	CharacterOverlay->KillFeedBox->AddChild(Entry);

	// 队列上限：超过 MaxKillFeedEntries 时，移除最旧的第 0 条（最上面那条）
	while (CharacterOverlay->KillFeedBox->GetChildrenCount() > MaxKillFeedEntries)
	{
		CharacterOverlay->KillFeedBox->RemoveChildAt(0);
	}
}

void ALumineHUD::RefreshScoreboard()
{
	if (!IsValid(KDTableWidget) || !KDTableWidget->IsInViewport()) return;
	AGameStateBase* GameStateBase = GetWorld()->GetGameState();
	if (!IsValid(GameStateBase)) return;
	
	TArray<FKDTableRow> Rows;
	// Get the player state array from the engine.
	for (APlayerState* PlayerState : GameStateBase->PlayerArray)
	{
		ALuminePlayerState* LuminePlayerState = Cast<ALuminePlayerState>(PlayerState);
		if (!IsValid(LuminePlayerState)) continue;
		FKDTableRow Row;
		// 将数据写入数组。
		Row.PlayerName = LuminePlayerState->GetPlayerSteamName();
		Row.Kills = LuminePlayerState->Kills;
		Row.Deaths = LuminePlayerState->Deaths;

		// 将数据加入数组！！！别忘了！！！
		Rows.Add(Row);
	}
	KDTableWidget->RefreshTable(Rows);
}

void ALumineHUD::ToggleScoreboard()
{
	if (!IsValid(KDTableClass)) return;
	if (!IsValid(KDTableWidget))
	{
		APlayerController* PlayerController = GetOwningPlayerController();
		if (!IsValid(PlayerController)) return;
		KDTableWidget = CreateWidget<UKDTableWidget>(PlayerController, KDTableClass);
		if (!IsValid(KDTableWidget)) return;
	}
	
	if (KDTableWidget->IsInViewport())
	{
		//  如果已经显示了，把它从viewport中移除。
		KDTableWidget->RemoveFromParent();
	}
	else
	{
		// AddToViewport first, then refresh the data.
		KDTableWidget->AddToViewport(10);
		RefreshScoreboard();
	}

	RefreshPanelMouseMode();
}

void ALumineHUD::CloseScoreboard()
{
	if (IsValid(KDTableWidget) && KDTableWidget->IsInViewport())
	{
		KDTableWidget->RemoveFromParent();
		RefreshPanelMouseMode();
	}
}

bool ALumineHUD::IsAnyPanelOpen() const
{
	const bool bKDOpen = IsValid(KDTableWidget) && KDTableWidget->IsInViewport();
	const bool bPurchaseOpen = IsValid(PurchaseBoardWidget) && PurchaseBoardWidget->IsInViewport();
	const bool bSettingsOpen = IsValid(SettingsMenuWidget) && SettingsMenuWidget->IsInViewport();
	return bKDOpen || bPurchaseOpen || bSettingsOpen;
}

bool ALumineHUD::IsPurchaseBoardOpen() const
{
	return IsValid(PurchaseBoardWidget) && PurchaseBoardWidget->IsInViewport();
}

UUserWidget* ALumineHUD::GetOpenPanelWidget() const
{
	// 设置菜单最高优先：它 Z-order 最高且任意阶段可开，打开时应拿到 UI 焦点。
	if (IsValid(SettingsMenuWidget) && SettingsMenuWidget->IsInViewport())
	{
		return SettingsMenuWidget;
	}
	// 购买板优先：WarmUp 阶段只会开购买板，KD 板此时被门禁挡住不会打开。
	if (IsValid(PurchaseBoardWidget) && PurchaseBoardWidget->IsInViewport())
	{
		return PurchaseBoardWidget;
	}
	if (IsValid(KDTableWidget) && KDTableWidget->IsInViewport())
	{
		return KDTableWidget;
	}
	return nullptr;
}

void ALumineHUD::RefreshPanelMouseMode()
{
	APlayerController* PlayerController = GetOwningPlayerController();
	if (!IsValid(PlayerController)) return;

	if (ALuminePlayerController* LuminePlayerController = Cast<ALuminePlayerController>(PlayerController))
	{
		LuminePlayerController->RefreshUIMouseMode();
	}
}

void ALumineHUD::TogglePurchaseBoard()
{
	if (!IsValid(PurchaseBoardClass)) return;
	if (!IsValid(PurchaseBoardWidget))
	{
		APlayerController* PlayerController = GetOwningPlayerController();
		if (!IsValid(PlayerController)) return;
		PurchaseBoardWidget = CreateWidget<UPurchaseBoardWidget>(PlayerController, PurchaseBoardClass);
		if (!IsValid(PurchaseBoardWidget)) return;
	}

	if (PurchaseBoardWidget->IsInViewport())
	{
		PurchaseBoardWidget->RemoveFromParent();
	}
	else
	{
		// 打开前先刷新一次资金与按钮可用状态，避免显示旧数据。
		PurchaseBoardWidget->CheckWeaponAvailability();
		PurchaseBoardWidget->AddToViewport(10);
	}

	RefreshPanelMouseMode();
}

void ALumineHUD::ClosePurchaseBoard()
{
	if (IsValid(PurchaseBoardWidget) && PurchaseBoardWidget->IsInViewport())
	{
		PurchaseBoardWidget->RemoveFromParent();
		RefreshPanelMouseMode();
	}
}

void ALumineHUD::RefreshPurchaseBoard()
{
	// 未创建时不主动创建：购买板按需创建，没必要为刷新而实例化。
	if (!IsValid(PurchaseBoardWidget)) return;
	PurchaseBoardWidget->CheckWeaponAvailability();
}

void ALumineHUD::ToggleSettingsMenu()
{
	if (!IsValid(SettingsMenuClass)) return;

	if (!IsValid(SettingsMenuWidget))
	{
		APlayerController* PlayerController = GetOwningPlayerController();
		if (!IsValid(PlayerController)) return;
		SettingsMenuWidget = CreateWidget<USettingsMenuWidget>(PlayerController, SettingsMenuClass);
		if (!IsValid(SettingsMenuWidget)) return;
	}

	if (SettingsMenuWidget->IsInViewport())
	{
		SettingsMenuWidget->RemoveFromParent();
	}
	else
	{
		// 打开前用 GameInstance 里保存的值回填滑块，再用高 Z-order 叠到 HUD 最顶端。
		SettingsMenuWidget->RefreshFromSettings();
		SettingsMenuWidget->AddToViewport(20);
	}

	RefreshPanelMouseMode();
}

void ALumineHUD::CloseSettingsMenu()
{
	if (IsValid(SettingsMenuWidget) && SettingsMenuWidget->IsInViewport())
	{
		SettingsMenuWidget->RemoveFromParent();
		RefreshPanelMouseMode();
	}
}

bool ALumineHUD::IsSettingsMenuOpen() const
{
	return IsValid(SettingsMenuWidget) && SettingsMenuWidget->IsInViewport();
}

void ALumineHUD::DrawHUD()
{
	Super::DrawHUD();
	
	FVector2D ViewportSize;
	if (IsValid(GEngine) && bAllowDrawCrosshair)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
		const FVector2D ViewportCenter(ViewportSize.X/2.f, ViewportSize.Y/2.f);
		float SpreadScaled = CrosshairSpreadMax * HUDPackage.CrosshairSpread;
		Opacity = HUDPackage.CrosshairOpacity;
		
		if (IsValid(HUDPackage.CrosshairCenter))
		{
			FVector2D Spread(0.f, 0.f);
			DrawCrosshairs(HUDPackage.CrosshairCenter, ViewportCenter, Spread, HUDPackage.RGB);
		}
		if (IsValid(HUDPackage.CrosshairLeft))
		{
			FVector2D Spread(-SpreadScaled, 0.f);
			DrawCrosshairs(HUDPackage.CrosshairLeft, ViewportCenter, Spread, HUDPackage.RGB);
		}
		if (IsValid(HUDPackage.CrosshairRight))
		{
			FVector2D Spread(SpreadScaled, 0.f);
			DrawCrosshairs(HUDPackage.CrosshairRight, ViewportCenter, Spread, HUDPackage.RGB);
		}
		if (IsValid(HUDPackage.CrosshairTop))
		{
			FVector2D Spread(0.f, -SpreadScaled);
			DrawCrosshairs(HUDPackage.CrosshairTop, ViewportCenter, Spread, HUDPackage.RGB);
		}
		if (IsValid(HUDPackage.CrosshairBottom))
		{
			FVector2D Spread(0.f, SpreadScaled);
			DrawCrosshairs(HUDPackage.CrosshairBottom, ViewportCenter, Spread, HUDPackage.RGB);
		}
	}
}

void ALumineHUD::DrawCrosshairs(UTexture2D* Texture, FVector2D ViewportCenter, FVector2D Spread, FVector RGB)
{
	const float TextureWidth = Texture->GetSizeX();
	const float TextureHeight = Texture->GetSizeY();
	const FVector2D TextureDrawPoint(ViewportCenter.X - (TextureWidth / 2.f) + Spread.X, ViewportCenter.Y - (TextureHeight / 2.f) + Spread.Y);
	DrawTexture(Texture, TextureDrawPoint.X, TextureDrawPoint.Y, TextureWidth, 
		TextureHeight, 0.f, 0.f, 1.f, 1.f, FLinearColor(RGB.X, RGB.Y, RGB.Z,Opacity));
}

