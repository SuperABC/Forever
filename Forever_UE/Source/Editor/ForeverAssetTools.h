#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "ForeverAssetTools.generated.h"

class UPhysicsAsset;
class USkeletalMesh;
class UTexture2D;
class UTexture2DArray;

// BuildBoxPhysicsAsset的一条：挂在bone上的一个盒体。center/halfExtent按骨骼网格的组件空间(参考姿势下的模型坐标，
// 和骨骼网格包围盒同一个坐标系)写，盒体的边和模型的xyz轴对齐；函数内部换算到骨骼局部。
USTRUCT(BlueprintType)
struct FForeverBoxBody
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Box")
	FName bone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Box")
	FVector center = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Box")
	FVector halfExtent = FVector(50.f);

	// true=跟随动画(Kinematic)：这个碰撞体不参与物理模拟，每帧跟着骨骼的动画姿势走(炮塔、机械臂)。
	// false=参与模拟(根骨上的车体必须是false)。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Box")
	bool bFollowAnimation = false;
};

// 资产制作工具(只在编辑器里，给Python脚本调)，见ForeverTools.md。
UCLASS()
class FOREVERTOOLS_API UForeverAssetTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 把磁盘上的一个内容目录挂成内容根路径并扫描资产，例如("/Sample/", ".../Forever_Mod/Sample/UE/Sample/Plugins/Sample/Content")。
	// 用途：在主工程的编辑器里制作、保存mod插件里的资产(主工程有全部C++类；游戏运行时的挂载是UForeverModSubsystem做的)。
	// 已经挂过同一个根路径时直接返回true。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools")
	static bool MountContent(const FString& rootPath, const FString& contentDir);

	// 给骨骼网格建一个只由盒体组成的物理资产并设成它的物理资产：每条boxes一个碰撞体，碰撞体两两之间不碰撞，没有约束。
	// assetPath是包路径(如/Sample/T-34-85/Models/PA_T34)，已存在就清空重建(引用它的蓝图不受影响)。两个资产都会存盘。
	// 失败(骨骼不存在等)返回nullptr并打Error日志。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools")
	static UPhysicsAsset* BuildBoxPhysicsAsset(USkeletalMesh* mesh, const FString& assetPath, const TArray<FForeverBoxBody>& boxes);

	// ---- 资产内部的对象(Niagara系统里的发射器/模块/渲染器这类，Python的接口够不着) ----
	// 用途：从引擎模板复制一份资产之后用脚本改它的参数。子对象用"相对资产所在包的路径"指代(ListSubobjects给出的那一串)。

	// 资产所在包里的全部对象，每条"<路径> (<类名>)"。classFilter非空时只列类名里含这段文字的(不分大小写)。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools")
	static TArray<FString> ListSubobjects(UObject* asset, const FString& classFilter);

	// 一个子对象的全部可编辑属性，每条"<属性名>=<值的文本写法>"。找不到返回空数组并打Error。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools")
	static TArray<FString> DumpSubobject(UObject* asset, const FString& subobjectPath);

	// 改子对象的一个属性：value是值的文本写法(同DumpSubobject给出的格式，结构体可以只写要改的成员)。
	// 走编辑器改属性的通知(PreEditChange/PostEditChangeProperty)，并把包标脏；存盘由调用方做。失败返回false并打Error。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools")
	static bool SetSubobjectProperty(UObject* asset, const FString& subobjectPath, const FString& property, const FString& value);

	// 用一组尺寸、格式相同的2D贴图建(或重建)贴图数组资产assetPath，第i层=textures[i]。压缩、sRGB、贴图组照第一张；
	// maxSize>0时限制烘焙尺寸(MaxTextureSize)。Python访问不到贴图数组工厂的InitialTextures，所以放在这里。存盘。失败返回nullptr并打Error。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools")
	static UTexture2DArray* BuildTextureArray(const FString& assetPath, const TArray<UTexture2D*>& textures, int32 maxSize);

	// 给骨骼网格自动减面生成LOD：trianglePercents[i]、screenSizes[i]是LOD(i+1)的三角形比例(0~1，相对LOD0)和切换屏幕尺寸。
	// 原有的LOD1以上先删掉。Python改不了每级LOD的减面设置，所以放在这里。不存盘(调用方存)。成功返回true。
	UFUNCTION(BlueprintCallable, Category = "Forever|Tools")
	static bool GenerateSkeletalLods(USkeletalMesh* mesh, const TArray<float>& trianglePercents, const TArray<float>& screenSizes);
};
