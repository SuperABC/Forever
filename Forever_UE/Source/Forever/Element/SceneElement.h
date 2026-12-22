#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "SceneElement.generated.h"

// 一类Actor按距离加载/销毁的范围(ASceneElement::GetRange的结果)。
struct FSceneElementRange
{
	bool bCustom = false; // 这个类自己定了范围(填了正数或常驻)；false=按所在那一类原来的规则
	bool bAlways = false; // 常驻：世界生成完就加载，不销毁
	float load = 0.f;     // 近到这个距离(cm)加载
	float unload = 0.f;   // 远过这个距离(cm)销毁，一定大于load
};

// 场景里按距离加载和销毁的Actor的共同父类：门(ADoorElement)、红绿灯(ATrafficLightElement)、地上的物品(AAssetElement)，
// 以及mod自己的Actor蓝图(想自己定显示距离就继承它)。这里只有两个距离；什么时候加载、销毁仍由各自的框架组件做，
// 距离怎么量(水平/直线、从玩家还是相机)也是各类自己的。见SceneElement.md。
UCLASS()
class FOREVER_API ASceneElement : public AActor
{
	GENERATED_BODY()

public:
	// 加载距离(cm)。0=按这一类原来的规则；正数=近到这个距离就加载；负数=常驻(世界生成完就加载，不销毁)。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scene")
	float loadDistance = 0.f;

	// 销毁距离(cm)。不大于加载距离(包括没填)时取加载距离的1.15倍，免得在边界上反复加载。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scene")
	float unloadDistance = 0.f;

	// 读一个类的类默认值。不是ASceneElement的子类、或loadDistance是0：bCustom=false。
	static FSceneElementRange GetRange(const UClass* actorClass);
};
