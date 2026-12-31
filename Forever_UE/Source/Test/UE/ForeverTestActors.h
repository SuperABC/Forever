#pragma once

#include "CoreMinimal.h"
#include "Element/SceneElement.h"
#include "ForeverTestActors.generated.h"

// assets套件用的三个空Actor：只为了带上不同的显示距离(ASceneElement)，看摆件组件是不是按每件自己的距离生成和销毁。
UCLASS()
class AForeverTestFarActor : public ASceneElement
{
	GENERATED_BODY()
public:
	AForeverTestFarActor() { loadDistance = 1.e7f; } // 100公里：怎么都在范围里
};

UCLASS()
class AForeverTestAlwaysActor : public ASceneElement
{
	GENERATED_BODY()
public:
	AForeverTestAlwaysActor() { loadDistance = -1.f; } // 常驻
};

UCLASS()
class AForeverTestCloseActor : public ASceneElement
{
	GENERATED_BODY()
public:
	AForeverTestCloseActor() { loadDistance = 10.f; unloadDistance = 50.f; } // 10厘米：测试里离相机几十米，不会生成
};
