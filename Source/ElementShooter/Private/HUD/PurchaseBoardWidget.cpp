
#include "HUD/PurchaseBoardWidget.h"

#include "Character/Lumine.h"
#include "Component/EconomyManagementComponent.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

namespace
{
	const TCHAR* NoHoverInfoText = TEXT("悬停在武器面板以获取详细信息。");
	const TCHAR* RifleInfoText = TEXT("Pyro Rifle：Pyro Cinder：突击步枪，发射火属性的子弹。子弹命中敌人会造成火属性的附着。\n支持的元素爆发：\n超载（火+雷），融化（火+冰），蒸发（火+水）。");
	const TCHAR* SMGInfoText = TEXT("Electro SMG：Electro Pulse：冲锋枪，发射雷属性的子弹。子弹命中敌人会造成雷属性的附着。\n支持的元素爆发：\n超载（火+雷），超导（雷+冰），感电（雷+水）。");
	const TCHAR* SniperInfoText = TEXT("Cryo Sniper：狙击枪，发射冰属性的子弹。子弹命中敌人会造成冰属性的附着。\n支持的元素爆发：\n融化（火+冰），超导（雷+冰），冻结（冰+水）。");
	const TCHAR* ShotgunInfoText = TEXT("Hydro Shotgun：Hydro Surge：霰弹枪，发射水属性的子弹。子弹命中敌人会造成水属性的附着。\n支持的元素爆发：\n蒸发（火+水），感电（雷+水），冻结（冰+水）。");
	const TCHAR* PistolText = TEXT("Pistol：手枪，发射的子弹没有元素附着。\n“没办法，毕竟价格摆在这。”");
	const TCHAR* RevolverInfoText = TEXT("Revolver：左轮手枪，射速较慢，单发威力更高，发射的子弹没有元素附着。\n“慢一点，但每一发都要算数。”");
}

void UPurchaseBoardWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	
	if (IsValid(PurchaseSMGButton))
	{
		PurchaseSMGButton->OnClicked.AddDynamic(this, &UPurchaseBoardWidget::OnSMGButtonClicked);
		PurchaseSMGButton->OnHovered.AddDynamic(this, &UPurchaseBoardWidget::OnSMGButtonHovered);
		PurchaseSMGButton->OnUnhovered.AddDynamic(this, &UPurchaseBoardWidget::OnAnyButtonUnhovered);
	}
	if (IsValid(PurchaseRifleButton))
	{
		PurchaseRifleButton->OnClicked.AddDynamic(this, &UPurchaseBoardWidget::OnRifleButtonClicked);
		PurchaseRifleButton->OnHovered.AddDynamic(this, &UPurchaseBoardWidget::OnRifleButtonHovered);
		PurchaseRifleButton->OnUnhovered.AddDynamic(this, &UPurchaseBoardWidget::OnAnyButtonUnhovered);
	}
	if (IsValid(PurchaseSniperButton))
	{
		PurchaseSniperButton->OnClicked.AddDynamic(this, &UPurchaseBoardWidget::OnSniperButtonClicked);
		PurchaseSniperButton->OnHovered.AddDynamic(this, &UPurchaseBoardWidget::OnSniperButtonHovered);
		PurchaseSniperButton->OnUnhovered.AddDynamic(this, &UPurchaseBoardWidget::OnAnyButtonUnhovered);
	}
	if (IsValid(PurchaseShotgunButton))
	{
		PurchaseShotgunButton->OnClicked.AddDynamic(this, &UPurchaseBoardWidget::OnShotgunButtonClicked);
		PurchaseShotgunButton->OnHovered.AddDynamic(this, &UPurchaseBoardWidget::OnShotgunButtonHovered);
		PurchaseShotgunButton->OnUnhovered.AddDynamic(this, &UPurchaseBoardWidget::OnAnyButtonUnhovered);
	}
	if (IsValid(PurchasePistolButton))
	{
		PurchasePistolButton->OnClicked.AddDynamic(this, &UPurchaseBoardWidget::OnPistolButtonClicked);
		PurchasePistolButton->OnHovered.AddDynamic(this, &UPurchaseBoardWidget::OnPistolButtonHovered);
		PurchasePistolButton->OnUnhovered.AddDynamic(this, &UPurchaseBoardWidget::OnAnyButtonUnhovered);
	}
	if (IsValid(PurchaseRevolverButton))
	{
		PurchaseRevolverButton->OnClicked.AddDynamic(this, &UPurchaseBoardWidget::OnRevolverButtonClicked);
		PurchaseRevolverButton->OnHovered.AddDynamic(this, &UPurchaseBoardWidget::OnRevolverButtonHovered);
		PurchaseRevolverButton->OnUnhovered.AddDynamic(this, &UPurchaseBoardWidget::OnAnyButtonUnhovered);
	}

	// 初始（未悬停任何按钮）显示 NoHover 提示文字。
	SetInfoText(NoHoverInfoText);

	CheckWeaponAvailability();
}

void UPurchaseBoardWidget::SetInfoText(const FString& Text)
{
	if (IsValid(InfoText))
	{
		InfoText->SetText(FText::FromString(Text));
	}
}

void UPurchaseBoardWidget::OnSMGButtonHovered()
{
	SetInfoText(SMGInfoText);
}

void UPurchaseBoardWidget::OnRifleButtonHovered()
{
	SetInfoText(RifleInfoText);
}

void UPurchaseBoardWidget::OnSniperButtonHovered()
{
	SetInfoText(SniperInfoText);
}

void UPurchaseBoardWidget::OnShotgunButtonHovered()
{
	SetInfoText(ShotgunInfoText);
}

void UPurchaseBoardWidget::OnPistolButtonHovered()
{
	SetInfoText(PistolText);
}

void UPurchaseBoardWidget::OnRevolverButtonHovered()
{
	SetInfoText(RevolverInfoText);
}

void UPurchaseBoardWidget::OnAnyButtonUnhovered()
{
	SetInfoText(NoHoverInfoText);
}

void UPurchaseBoardWidget::OnSMGButtonClicked()
{
	RequestPurchase(EWeaponType::EWT_SMG);
}

void UPurchaseBoardWidget::OnRifleButtonClicked()
{
	RequestPurchase(EWeaponType::EWT_Rifle);
}

void UPurchaseBoardWidget::OnSniperButtonClicked()
{
	RequestPurchase(EWeaponType::EWT_SniperRifle);
}

void UPurchaseBoardWidget::OnShotgunButtonClicked()
{
	RequestPurchase(EWeaponType::EWT_Shotgun);
}

void UPurchaseBoardWidget::OnPistolButtonClicked()
{
	RequestPurchase(EWeaponType::EWT_Pistol);
}

void UPurchaseBoardWidget::OnRevolverButtonClicked()
{
	RequestPurchase(EWeaponType::EWT_Revolver);
}

void UPurchaseBoardWidget::RequestPurchase(EWeaponType WeaponType)
{
	Character = IsValid(Character)? Character : Cast<ALumine>(GetOwningPlayerPawn());
	if (!IsValid(Character)) return;
	EcoComp = Character->GetEcoManaComponent();
	if (IsValid(EcoComp))
	{
		// 只发购买请求，不在这里用客户端的旧 CurrentValue 刷新面板。
		// 权威结果由服务器扣款后经 SetHUDCurrentValue -> RefreshPurchaseBoard 统一回写，
		// 避免点击瞬间用尚未同步的旧值刷出"钱没变/还能买"的假象。
		EcoComp->Server_PurchaseWeapon(WeaponType);
	}
	
}

void UPurchaseBoardWidget::CheckWeaponAvailability()
{
	// 每一次进入新的回合/点击购买后都需要刷新。
	Character = IsValid(Character)? Character : Cast<ALumine>(GetOwningPlayerPawn());
	if (!IsValid(Character)) return;
	EcoComp = Character->GetEcoManaComponent();
	if (!IsValid(EcoComp)) return;

	// 经济 HUD：显示当前资金与购买提示（数据来自服务器复制的 CurrentValue）。
	if (IsValid(ValueText))
	{
		ValueText->SetText(FText::FromString(FString::Printf(TEXT("$%d"), EcoComp->CurrentValue)));
	}

	TMap<EWeaponType, int32>& LocalWpnValueMap = EcoComp->WeaponValue;
	for (auto& WpnEntry : LocalWpnValueMap)
	{
		const bool bAbleToBuy = WpnEntry.Value <= EcoComp->CurrentValue;
		// 根据资金的情况，去判断是否需要启用这些按钮。
		switch (WpnEntry.Key)
		{
		case EWeaponType::EWT_Rifle:
			if (IsValid(PurchaseRifleButton)) PurchaseRifleButton->SetIsEnabled(bAbleToBuy);
			break;
		case EWeaponType::EWT_SMG:
			if (IsValid(PurchaseSMGButton)) PurchaseSMGButton->SetIsEnabled(bAbleToBuy);
			break;
		case EWeaponType::EWT_Shotgun:
			if (IsValid(PurchaseShotgunButton)) PurchaseShotgunButton->SetIsEnabled(bAbleToBuy);
			break;
		case EWeaponType::EWT_SniperRifle:
			if (IsValid(PurchaseSniperButton)) PurchaseSniperButton->SetIsEnabled(bAbleToBuy);
			break;
		case EWeaponType::EWT_Pistol:
			if (IsValid(PurchasePistolButton)) PurchasePistolButton->SetIsEnabled(bAbleToBuy);
			break;
		case EWeaponType::EWT_Revolver:
			if (IsValid(PurchaseRevolverButton)) PurchaseRevolverButton->SetIsEnabled(bAbleToBuy);
			break;
		default:
			break;
		}
	}
}
