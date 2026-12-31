#pragma once

#include "CoreMinimal.h"
#include "Framework/ForeverFrameworkComponent.h"
#include "ForeverGreenFrameworkComponent.generated.h"

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class Map;

// 绿化区(Green)的自定义模型：把Green::GetDecorations()按mesh合并成ISM常驻(绿化区没有LOD，数量也少)。
// 绿化区地面：Map::BuildGreenGround算出的三角形(只在可建设格子上)铺成一个程序网格，每块绿化区一个section，比可建设地面高19.95cm(比楼体空隙地面、人行道的20cm低一点点，压在人行道下面)，边缘一圈侧壁，不投影。
// 树不在这里，走ForeverVegetationFrameworkComponent；圆/导航不画，见ForeverTrafficFrameworkComponent的导航线。
// 详见ForeverGreenFrameworkComponent.md。
UCLASS()
class FOREVER_API UForeverGreenFrameworkComponent : public UForeverFrameworkComponent
{
	GENERATED_BODY()

public:
	UForeverGreenFrameworkComponent();

	// 由AForeverFrameworkActor在Map::InitGreens()和地形生成之后调用一次(Z要取地形高度)。
	void GenerateGreens(Map* inMap);

private:
	UInstancedStaticMeshComponent* GetOrCreateISM(UStaticMesh* mesh);
	void BuildGrounds(Map* inMap);

	UPROPERTY()
	TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>> meshInstances;

	// 全部绿化区地面共用的程序网格(重新生成时先销毁旧的)。
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> groundMesh;
};
