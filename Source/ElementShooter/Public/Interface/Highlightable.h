#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Highlightable.generated.h"

UINTERFACE()
class UHighlightable : public UInterface
{
	GENERATED_BODY()
};

class ELEMENTSHOOTER_API IHighlightable
{
	GENERATED_BODY()

	// Add interface functions to this class. This is the class that will be inherited to implement this interface.
public:
	
	UFUNCTION(BlueprintNativeEvent, Category = "Inventory|Highlightable")
	void Highlight();
	
	UFUNCTION(BlueprintNativeEvent, Category = "Inventory|Highlightable")
	void UnHighlight();
	
};
