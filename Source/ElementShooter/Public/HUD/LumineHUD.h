
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "LumineHUD.generated.h"


class UKDTableWidget;
class UCharacterOverlay;
class UKillFeedEntryWidget;
class USniperScopeWidget;
class UPurchaseBoardWidget;
class USettingsMenuWidget;

USTRUCT()
struct FHUDPackage
{
	GENERATED_BODY()
public:
	
	UPROPERTY(VisibleAnywhere)
	UTexture2D* CrosshairCenter = nullptr;
	
	UPROPERTY(VisibleAnywhere)
	UTexture2D* CrosshairLeft = nullptr;
	
	UPROPERTY(VisibleAnywhere)
	UTexture2D* CrosshairRight = nullptr;
	
	UPROPERTY(VisibleAnywhere)
	UTexture2D* CrosshairTop = nullptr;
	
	UPROPERTY(VisibleAnywhere)
	UTexture2D* CrosshairBottom = nullptr;
	
	float CrosshairSpread;
	
	float CrosshairOpacity;
	
	FVector RGB = FVector(1.f, 1.f, 1.f);
	
};

UCLASS()
class ELEMENTSHOOTER_API ALumineHUD : public AHUD
{
	GENERATED_BODY()
	
public:
	
	// Called every frame
	virtual void DrawHUD() override;
	
	void AddCharacterOverlay();

	/** 狙击开镜序列：+1 正放 / -1 倒放（由 Controller 转发到本地 Widget）。 */
	void SetSniperScope(bool bZoomIn);

	/** 强制收起狙击镜（死亡 / 换枪 / 丢枪）。 */
	void ResetSniperScope();

	void AddKillFeedEntry(const FString& AttackerName, const FString& VictimName);

	void ToggleScoreboard();
	// 强制收起 KD 板（状态切换到 WarmUp 时由 Controller 调用）。
	void CloseScoreboard();

	void TogglePurchaseBoard();
	// 强制收起购买板（离开 WarmUp 时由 Controller 调用）。
	void ClosePurchaseBoard();

	// 资金变化时刷新购买板的资金文本与按钮可用性，保持与常驻 HUD 同步。
	void RefreshPurchaseBoard();

	// 设置二级菜单（叠在 HUD 最顶端）。任意阶段可开，不受 WarmUp/战斗门禁限制。
	void ToggleSettingsMenu();
	void CloseSettingsMenu();
	bool IsSettingsMenuOpen() const;

	// 是否有任意面板（KD 板 / 购买板 / 设置菜单）当前在视口中显示，供 Controller 决定鼠标/输入模式。
	bool IsAnyPanelOpen() const;

	// 购买板是否打开：供 Character 的 bIsInputLocked 判定是否锁住移动/开火/丢枪/换枪等输入。
	// 与 IsAnyPanelOpen 的区别：KD 板（记分板）只读、不锁游戏输入，不应算进来。
	bool IsPurchaseBoardOpen() const;

	// 返回当前打开的面板 Widget（购买板优先，其次 KD 板），供 Controller 把 UI 焦点交给它。
	class UUserWidget* GetOpenPanelWidget() const;
	
	void RefreshScoreboard();

	FORCEINLINE void SetHUDPackage(const FHUDPackage& Package) {HUDPackage = Package;}

	UPROPERTY(EditAnywhere, Category="Player States")
	TSubclassOf<UUserWidget> CharacterOverlayClass;
	
	UPROPERTY(EditAnywhere, Category="Kill Feed")
	TSubclassOf<UKillFeedEntryWidget> KillFeedEntryClass;
	
	UPROPERTY(EditAnywhere, Category="Kill Feed")
	int32 MaxKillFeedEntries = 5;

	UPROPERTY()
	UCharacterOverlay* CharacterOverlay;
	
	UPROPERTY(EditAnywhere, Category="KD Table")
	TSubclassOf<UKDTableWidget> KDTableClass;

	/** 购买板 Widget 类，在蓝图 Details 里设为 WBP_PurchaseBoard。 */
	UPROPERTY(EditAnywhere, Category="Purchase Board")
	TSubclassOf<UPurchaseBoardWidget> PurchaseBoardClass;

	/** 设置二级菜单 Widget 类，在蓝图 Details 里设为 WBP_SettingsMenu。 */
	UPROPERTY(EditAnywhere, Category="Settings Menu")
	TSubclassOf<USettingsMenuWidget> SettingsMenuClass;

	/** 狙击开镜序列 Widget 类，在蓝图 Details 里设为 WBP_SniperScope。 */
	UPROPERTY(EditAnywhere, Category="Sniper Scope")
	TSubclassOf<USniperScopeWidget> SniperScopeClass;

	/** 常驻视口顶层的开镜序列控件实例。 */
	UPROPERTY()
	USniperScopeWidget* SniperScopeWidget;
	
	bool bAllowDrawCrosshair = true;

protected:
	
	virtual void BeginPlay() override;
	
private:
	
	void DrawCrosshairs(UTexture2D* Texture, FVector2D ViewportCenter, FVector2D Spread, FVector RGB);

	// 面板开关后通知 Controller 按最新面板状态刷新鼠标/输入模式。
	void RefreshPanelMouseMode();
	
	FHUDPackage HUDPackage;
	
	UPROPERTY(EditAnywhere)
	float CrosshairSpreadMax = 16.f;
	
	UPROPERTY(EditAnywhere)
	float Opacity;
	
	UPROPERTY()
	UKDTableWidget* KDTableWidget;

	UPROPERTY()
	UPurchaseBoardWidget* PurchaseBoardWidget;

	UPROPERTY()
	USettingsMenuWidget* SettingsMenuWidget;
	
};
