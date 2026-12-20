
#pragma once

#include "CoreMinimal.h"
#include "ElementBulletType.h"
#include "GameFramework/DamageType.h"
#include "ElementBullet.generated.h"

// 派生自UDamageType，在这个DamageType里面打包元素
UCLASS()
class ELEMENTSHOOTER_API UElementBullet : public UDamageType
{
	GENERATED_BODY()
	
public:
	
	UPROPERTY(EditAnywhere, Category = "Element")
	EElementDamageType ElementType;

	UPROPERTY(EditAnywhere, Category = "Element")
	float Duration;
	float Dps;
};
