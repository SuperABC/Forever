#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;
class USkeletalMeshComponent;
struct DecorationInstance;

// 带动画的自定义模型(DecorationInstance::animationPath非空)：meshPath是骨骼网格，单段动画模式循环播放，
// 随机起始时间。建筑(ABuildingElement)和园区(UForeverZoneFrameworkComponent)共用，设计见AnimatedDecoration.md。
namespace AnimatedDecoration {
	// 建一个骨骼网格组件挂到attachParent下、登记成owner的实例组件，摆在worldTransform。
	// 网格或动画加载失败打Warning返回nullptr。调用方负责销毁(和静态装饰一样)。
	USkeletalMeshComponent* Create(AActor* owner, USceneComponent* attachParent,
		const DecorationInstance& decoration, const FTransform& worldTransform);

	// 预加载这个装饰用到的骨骼网格和动画(进LOD时不卡)，加载到的资产追加进keepAlive(调用方用UPROPERTY数组持有，防GC)，
	// 失败打Warning。
	void WarmUp(const DecorationInstance& decoration, TArray<TObjectPtr<UObject>>& keepAlive);
}
