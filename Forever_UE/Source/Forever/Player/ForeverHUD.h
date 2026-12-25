#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ForeverHUD.generated.h"

// 左上角显示玩家所操控市民的生命值(测试用)；武器准星/弹药在各自的武器HUD蓝图里。详见ForeverHUD.md。
UCLASS()
class FOREVER_API AForeverHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
