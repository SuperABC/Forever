#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "player/canvas.h"

#include <string>
#include <vector>

#include "MapWidget.generated.h"

class UImage;
class UButton;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture2D;
class Building;
class Map;
class AForeverFrameworkActor;

// 游戏内地图：ToggleMap 开关，统一 ClosePanel 关闭；键位由界面栈按玩家绑定匹配。
// 每次缩放/平移/悬停/导航变化后按屏幕分辨率重画一帧(地形格子+抗锯齿的道路/园区/建筑/线路/导航路线)，
// 点建筑导航过去、清除按钮取消导航，详见MapWidget.md。
UCLASS()
class FOREVER_API UMapWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 由AForeverPlayerController::ToggleMap调用：可见就CloseMap，不可见就OpenMap。
	void ToggleMap();

	// 由界面栈的 ClosePanel 或关闭按钮调用：地图已经关着时什么都不做，
	// 不会把它打开——跟ToggleMap的区别就在这里，Esc只负责关。
	void CloseMap();

	// 加载阶段预热(AForeverFrameworkActor的"预热地图")：缓存地形颜色、建好显示材质，按游戏视口尺寸把当前缩放下的整张地图
	// 画一遍并建好贴图。第一次打开时就不用在打开那一刻做这些(原来第一帧控件还没有尺寸，DisplayImage没贴图，黑屏到重画完)。
	// 没有游戏视口(-nullrhi)时只缓存地形。
	void WarmUp();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float DeltaTime) override;
	// 站名：地图画面是一张逐像素画的贴图(没有文字)，所以起了名字的站点的名字在这里用Slate文字叠在上面，见MapWidget.md"站名"。
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	// 打开时是UI Only输入，Enhanced Input收不到键，Esc/M要在这里直接拦截。
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual void NativeOnFocusLost(const FFocusEvent& InFocusEvent) override;

	// 地图画面：C++每帧把它铺满整个地图控件，贴重画好的画面(经baseMapMaterial，UVScale=1/UVOffset=0；没配材质就直接贴图)。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> DisplayImage;

	// 玩家位置朝向标记(箭头贴图/Game/Blueprint/UI/Map/T_PlayerArrow，朝+X)，摆在跟DisplayImage同一个Canvas Panel里，
	// 每帧跟随玩家移动/转向重新摆放，尺寸固定kPlayerMarkerSize像素，见UpdatePlayerMarker()。
	static constexpr float kPlayerMarkerSize = 48.f;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> PlayerMarker;

	// 备用关闭按钮，Esc/M已经能关，这个给鼠标用户多一个选择。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CloseButton;

	// 清除目标(取消当前导航)，可选。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ClearTargetButton;

	// 导航到操控市民的家/工位(房间)，可选。打开地图时没有家/工位的那个按钮置灰。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> HomeButton;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> WorkplaceButton;

	UFUNCTION()
	void HandleCloseButtonClicked();
	UFUNCTION()
	void HandleClearTargetClicked();
	UFUNCTION()
	void HandleHomeClicked();
	UFUNCTION()
	void HandleWorkplaceClicked();

	// 显示地图画面用的材质(参数MapTexture/UVScale/UVOffset，Class Defaults指定)。现在画面已经按屏幕重画，
	// 材质只是原样显示(UVScale=1、UVOffset=0)。
	UPROPERTY(EditDefaultsOnly, Category = "Map")
	TObjectPtr<UMaterialInterface> baseMapMaterial;

private:
	void OpenMap();
	// 取消当前的按下/拖拽平移(捕获丢失、失焦或关闭地图)：不会按点击处理。
	void CancelDrag();

	// 操控市民的家(home=true)或工位所在房间的地址，经请求"citizen home/workplace"(不给name=操控的市民)，没有返回空。
	std::string FindFavoriteAddress(bool home) const;
	// 打开地图时按有没有家/工位启用两个按钮。
	void UpdateFavoriteButtons();
	void NavigateToFavorite(bool home);

	// 第一次打开(或预热)时缓存地图尺寸和每格地形颜色(地形不会变)，并建好显示材质。
	void EnsureResources();
	void CacheTerrain();

	// 按当前缩放/平移把整个画面重画进canvas(drawnKey.width/height像素，控件本地尺寸viewSize)。只在RedrawKey变了时调(NativeTick)，
	// 预热时用视口尺寸调一次。之后BlitCanvasToImage上传成贴图。
	void RedrawMap(const FVector2D& viewSize);
	void BlitCanvasToImage();

	// 拖拽/缩放后把uvOffset限制在地图范围内(公式见.cpp)。
	void ClampUVOffset();

	// 每帧：把玩家标记摆到玩家位置上、按朝向旋转。
	void UpdatePlayerMarker();

	// 每帧：DisplayImage铺满整个控件(兼容运行时改分辨率)。
	void FitDisplayImage();

	// "cover"缩放：按地图宽高比放大到两个方向都盖满视口，返回这块虚拟地图矩形的尺寸(控件本地单位)。
	// 缩放/平移、玩家标记、点选都按这块矩形(居中摆放)换算。
	FVector2D ComputeCoverSize(const FVector2D& viewportSize) const;

	// 地图单位 <-> 控件本地坐标(当前缩放/平移下)。
	FVector2D WorldToLocal(float x, float y) const;
	// 同上，但控件本地尺寸由调用方给(预热时控件还没排过版，没有几何尺寸)。
	FVector2D WorldToLocalIn(const FVector2D& viewSize, float x, float y) const;
	FVector2D LocalToWorld(const FVector2D& local) const;

	// 点在哪栋建筑的地图矩形里(和地图上画的那个旋转矩形一致)，没有返回nullptr。
	Building* FindBuildingAt(const FVector2D& world) const;

	AForeverFrameworkActor* GetFramework() const;

	Canvas canvas;

	// Map::GetSize()的宽高(格数)和每格地形颜色(行优先)，CacheTerrain()缓存。
	int mapGridWidth = 1;
	int mapGridHeight = 1;
	std::vector<Color> terrainColors;
	bool bTerrainCached = false;

	UPROPERTY()
	TObjectPtr<UTexture2D> texture;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> dynamicMapMaterial;

	// 上一次重画时的状态：任何一项变了就重画(缩放、平移、画布尺寸、悬停的建筑、导航目标、导航线版本)。
	struct FRedrawKey {
		int32 width = 0, height = 0;
		float zoom = 0.f;
		FVector2D offset = FVector2D::ZeroVector;
		const Building* hovered = nullptr;
		std::string target;
		uint32 guideRevision = 0;
		bool operator==(const FRedrawKey& o) const {
			return width == o.width && height == o.height && zoom == o.zoom && offset == o.offset
				&& hovered == o.hovered && target == o.target && guideRevision == o.guideRevision;
		}
	};
	FRedrawKey drawnKey;
	bool bEverDrawn = false;

	// 鼠标下的建筑(悬停高亮)。
	Building* hoveredBuilding = nullptr;


	float zoomLevel = 1.f;
	FVector2D uvOffset = FVector2D::ZeroVector;

	// 左键按下：拖动超过kClickSlop像素才算拖拽平移，否则抬起时算点击(点建筑导航)。
	bool bPressed = false;
	bool bDragging = false;
	FVector2D pressScreenPos = FVector2D::ZeroVector;
	FVector2D lastDragScreenPos = FVector2D::ZeroVector;

	static constexpr float kMinZoom = 1.f;
	static constexpr float kMaxZoom = 10.f;
	static constexpr float kZoomStep = 0.15f;
	static constexpr float kClickSlop = 5.f;
};
