#include "UI/MapWidget.h"

#include "Framework/CoreGuard.h"

#include "Components/Image.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

#include "Framework/ForeverFrameworkActor.h"
#include "map/map.h"
#include "map/zone.h"
#include "map/building.h"
#include "map/geometry.h"
#include "traffic/traffic.h"
#include "traffic/route.h"
#include "traffic/station.h"

#include <cmath>
#include <unordered_map>
#include <unordered_set>

#undef UpdateResource


namespace {

	// FNV-1a字符串哈希——用来把地形type/园区建筑name映射成固定的色相，同一个名字不管重启
	// 多少次都是同一个颜色，更稳定、也不会采到过暗/过灰的颜色
	// (饱和度/明度固定，只有色相随哈希变化)，见MapWidget.md"颜色方案"一节。
	uint32 HashStringFNV1a(const std::string& s) {
		uint32 h = 2166136261u;
		for (char c : s) {
			h ^= static_cast<uint8>(c);
			h *= 16777619u;
		}
		return h;
	}

	Color HSVtoRGB(float hue, float saturation, float value) {
		float c = value * saturation;
		float x = c * (1.f - std::fabs(std::fmod(hue / 60.f, 2.f) - 1.f));
		float m = value - c;
		float r = 0.f, g = 0.f, b = 0.f;
		if (hue < 60.f) { r = c; g = x; b = 0.f; }
		else if (hue < 120.f) { r = x; g = c; b = 0.f; }
		else if (hue < 180.f) { r = 0.f; g = c; b = x; }
		else if (hue < 240.f) { r = 0.f; g = x; b = c; }
		else if (hue < 300.f) { r = x; g = 0.f; b = c; }
		else { r = c; g = 0.f; b = x; }
		return Color{
			static_cast<uint8_t>((r + m) * 255.f),
			static_cast<uint8_t>((g + m) * 255.f),
			static_cast<uint8_t>((b + m) * 255.f),
			255 };
	}

	Color ColorForName(const std::string& name, std::unordered_map<std::string, Color>& cache) {
		auto it = cache.find(name);
		if (it != cache.end()) {
			return it->second;
		}

		// 色相离散分桶(12桶x30度，桶内小抖动)，饱和度/明度各二选一(柔和低饱和)：名字少时纯连续映射会让相邻哈希的颜色
		// 几乎分不出来。纯按名字算，同名字跨session同色。固定异或盐值只是把"plain"挪出和玩家朝向箭头撞色的蓝色桶。
		uint32 h = HashStringFNV1a(name) ^ 0x27D4EB2Fu;
		int hueBin = h % 12;
		float hueJitter = static_cast<float>((h / 12) % 100) / 100.f * 20.f; // 0~20°，不超出30°一格的范围
		float hue = hueBin * 30.f + hueJitter;
		// 低饱和柔和色调(莫兰迪风)：高饱和纯色铺满地图很刺眼，饱和度0.42~0.62，明度0.58~0.74。
		float saturation = ((h / 1200) % 2 == 0) ? 0.42f : 0.62f;
		float value = ((h / 2400) % 2 == 0) ? 0.58f : 0.74f;

		Color color = HSVtoRGB(hue, saturation, value);
		cache[name] = color;
		return color;
	}

	Color Darken(Color c, float factor) {
		return Color{
			static_cast<uint8_t>(c.r * factor),
			static_cast<uint8_t>(c.g * factor),
			static_cast<uint8_t>(c.b * factor),
			c.a };
	}

	// 园区/建筑footprint——Zone/Building都是Quad(中心+尺寸)带自己的GetRotation()(弧度)，
	// 不是轴对齐矩形，不能用Canvas::PutRect(只能画轴对齐矩形)，
	// 拆成2个三角形填充，再叠4条深一点的边框线区分层次。
	void DrawQuadFootprint(Canvas& canvas, float centerX, float centerY, float sizeX, float sizeY,
		float rotationRadians, int scale, Color fillColor) {
		float hx = sizeX * 0.5f, hy = sizeY * 0.5f;
		float cosT = std::cos(rotationRadians), sinT = std::sin(rotationRadians);
		const FVector2D local[4] = { {-hx,-hy}, {hx,-hy}, {hx,hy}, {-hx,hy} };
		FIntPoint pts[4];
		for (int i = 0; i < 4; i++) {
			float wx = centerX + local[i].X * cosT - local[i].Y * sinT;
			float wy = centerY + local[i].X * sinT + local[i].Y * cosT;
			pts[i] = FIntPoint(FMath::RoundToInt(wx * scale), FMath::RoundToInt(wy * scale));
		}

		canvas.SetColor(fillColor.r, fillColor.g, fillColor.b);
		canvas.PutTriangle(pts[0].X, pts[0].Y, pts[1].X, pts[1].Y, pts[2].X, pts[2].Y, true);
		canvas.PutTriangle(pts[0].X, pts[0].Y, pts[2].X, pts[2].Y, pts[3].X, pts[3].Y, true);

		Color borderColor = Darken(fillColor, 0.6f);
		canvas.SetColor(borderColor.r, borderColor.g, borderColor.b);
		for (int i = 0; i < 4; i++) {
			int j = (i + 1) % 4;
			canvas.PutLine(pts[i].X, pts[i].Y, pts[j].X, pts[j].Y);
		}
	}

	// 公共交通叠加层(画在轨道之后、最上层)，见MapWidget.md"公共交通"一节：
	// 1) 不铺轨的线路(公交走路网车道、航线走空中连线)按Route::GetLines()的run->piece->connection采样画细线，
	//    每条运行线路一个颜色(按"线路名#下标"哈希，跨session稳定)；铺轨线路(火车)已经画了真实轨道，不重复画。
	// 2) 站点：白边实心圆，颜色按站点类别(Station::GetStationType()，由站点mod决定)哈希，同类站同色；挂在建筑上的
	//    站(火车站、机场)画大圈、取建筑中心，贴路站(公交站)画小圈、取唯一的停靠位。Core的站名是"Station<n>"编号，不写字。
	void DrawTransitOverlay(Canvas& canvas, const Traffic& traffic, int scale) {
		std::unordered_map<std::string, Color> lineColors;
		const int linePixels = FMath::Max(1, scale / 3);
		for (const auto& [routeName, route] : traffic.GetRoutes()) {
			if (!route || route->ShouldInstantiate()) continue;
			const auto& lines = route->GetLines();
			for (size_t lineIndex = 0; lineIndex < lines.size(); lineIndex++) {
				const Color color = Darken(ColorForName(routeName + "#" + std::to_string(lineIndex), lineColors), 0.8f);
				canvas.SetColor(color.r, color.g, color.b);
				std::unordered_set<const TrackPath*> drawnPaths;
				for (const auto& run : lines[lineIndex].runs) {
					for (const auto& piece : run.pieces) {
						if (!piece.path || !drawnPaths.insert(piece.path.get()).second) continue;
						for (const Connection* segment : piece.path->connections) {
							if (!segment) continue;
							constexpr int kSamples = 8;
							Node prev = segment->GetPoint(0.f);
							for (int i = 1; i <= kSamples; i++) {
								Node cur = segment->GetPoint(static_cast<float>(i) / kSamples);
								canvas.PutLine(
									FMath::RoundToInt(prev.GetX() * scale), FMath::RoundToInt(prev.GetY() * scale),
									FMath::RoundToInt(cur.GetX() * scale), FMath::RoundToInt(cur.GetY() * scale),
									linePixels);
								prev = cur;
							}
						}
					}
				}
			}
		}

		std::unordered_map<std::string, Color> stationColors;
		for (const auto& [stationName, station] : traffic.GetStations()) {
			if (!station || !station->IsValid()) continue;
			const Building* stationBuilding = station->GetBuilding();
			float x = 0.f, y = 0.f;
			if (stationBuilding) {
				x = stationBuilding->GetPosX();
				y = stationBuilding->GetPosY();
			}
			else if (!station->GetStops().empty()) {
				x = station->GetStops().front().x;
				y = station->GetStops().front().y;
			}
			else {
				continue;
			}
			const Color color = ColorForName("station:" + station->GetStationType(), stationColors);
			const int radius = FMath::Max(3, FMath::RoundToInt(scale * (stationBuilding ? 2.5f : 1.2f)));
			const int px = FMath::RoundToInt(x * scale), py = FMath::RoundToInt(y * scale);
			canvas.SetColor(255, 255, 255);
			canvas.PutCircle(px, py, radius + FMath::Max(1, scale / 4), true);
			canvas.SetColor(color.r, color.g, color.b);
			canvas.PutCircle(px, py, radius, true);
		}
	}

} // namespace

void UMapWidget::NativeConstruct() {
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Collapsed);
	SetIsFocusable(true);

	if (CloseButton) {
		CloseButton->OnClicked.AddDynamic(this, &UMapWidget::HandleCloseButtonClicked);
	}
}

void UMapWidget::NativeTick(const FGeometry& MyGeometry, float DeltaTime) {
	Super::NativeTick(MyGeometry, DeltaTime);
	CORE_GUARD_BEGIN("UMapWidget::NativeTick")

	if (GetVisibility() != ESlateVisibility::Visible) return;
	ResizeDisplayImageToCoverViewport();
	UpdatePlayerMarker();
	CORE_GUARD_END
}

FReply UMapWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	const FKey key = InKeyEvent.GetKey();
	if (key == EKeys::Escape || key == EKeys::M) {
		CloseMap();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void UMapWidget::ToggleMap() {
	if (GetVisibility() == ESlateVisibility::Visible) CloseMap();
	else OpenMap();
}

void UMapWidget::OpenMap() {
	if (GetVisibility() == ESlateVisibility::Visible) return;

	if (!bMapDrawn) {
		DrawFullMap();
		BlitCanvasToImage();
		bMapDrawn = true;

		if (DisplayImage && baseMapMaterial) {
			dynamicMapMaterial = UMaterialInstanceDynamic::Create(baseMapMaterial, this);
			if (dynamicMapMaterial) {
				if (texture) {
					dynamicMapMaterial->SetTextureParameterValue(TEXT("MapTexture"), texture);
				}
				DisplayImage->SetBrushFromMaterial(dynamicMapMaterial);
			}
		}
		ApplyZoomPanToMaterial();
	}

	SetVisibility(ESlateVisibility::Visible);
	previousDilation = UGameplayStatics::GetGlobalTimeDilation(this);
	UGameplayStatics::SetGlobalTimeDilation(this, 0.f);

	if (APlayerController* playerController = GetOwningPlayer()) {
		playerController->bShowMouseCursor = true;
		UWidgetBlueprintLibrary::SetInputMode_UIOnlyEx(playerController, this, EMouseLockMode::DoNotLock, false);
		SetKeyboardFocus();
	}
}

void UMapWidget::CloseMap() {
	if (GetVisibility() != ESlateVisibility::Visible) return;

	SetVisibility(ESlateVisibility::Collapsed);
	UGameplayStatics::SetGlobalTimeDilation(this, previousDilation);
	bDragging = false;

	if (APlayerController* playerController = GetOwningPlayer()) {
		playerController->bShowMouseCursor = false;
		UWidgetBlueprintLibrary::SetInputMode_GameOnly(playerController);
		UWidgetBlueprintLibrary::SetFocusToGameViewport();
	}
}

void UMapWidget::HandleCloseButtonClicked() {
	CloseMap();
}

void UMapWidget::DrawFullMap() {
	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	Map* map = framework ? framework->GetMap() : nullptr;
	if (!map) return;

	auto size = map->GetSize();
	int mapWidth = size.first, mapHeight = size.second;
	if (mapWidth <= 0 || mapHeight <= 0) return;

	mapGridWidth = mapWidth;
	mapGridHeight = mapHeight;

	int scale = FMath::Clamp(kTargetResolution / FMath::Max(mapWidth, mapHeight), 1, kMaxSuperSample);
	canvas.Init(mapWidth * scale, mapHeight * scale);

	// 地形：按格填块，PutRect只用在这里——地形格子是轴对齐规则网格，没有旋转角，PutRect
	// 填一个倍数×倍数的色块代替单像素PutPixel，画布分辨率更高、边界更清晰。
	// 颜色由地形mod指定(TerrainMod::SetMapColor)；没有mod的默认地形"plain"用草地绿，其余没指定的退回名字哈希色。
	std::unordered_map<std::string, Color> terrainColors;
	for (const auto& [terrainName, appearance] : map->GetTerrainAppearances()) {
		const TerrainMapColor& mapColor = appearance.mapColor;
		if (mapColor.has) terrainColors[terrainName] = Color{ mapColor.r, mapColor.g, mapColor.b, 255 };
	}
	if (!terrainColors.count("plain")) terrainColors["plain"] = Color{ 150, 176, 112, 255 };
	for (int y = 0; y < mapHeight; y++) {
		for (int x = 0; x < mapWidth; x++) {
			Color color = ColorForName(map->GetTerrain(x, y), terrainColors);
			canvas.SetColor(color.r, color.g, color.b);
			canvas.PutRect(x * scale, y * scale, (x + 1) * scale - 1, (y + 1) * scale - 1, true);
		}
	}

	// 大路：Map::GetRoads()只装大路，不含小路/人行道(GetPathRoads()是另一批，这次按要求
	// 不画)。沿曲线采样几个点、分段画等宽线，贴合Road::GetTotalWidth()的真实宽度——用
	// Canvas::PutLine(...,width)这个新加的粗线primitive(内部是填充矩形，不是多条1像素
	// 线堆叠)，斜线方向不会再有缝隙。
	for (const Road* road : map->GetRoads()) {
		if (!road) continue;
		int widthPixels = FMath::Max(1, FMath::RoundToInt(road->GetTotalWidth() * scale));
		constexpr int kSamples = 8;
		Node prev = road->GetPoint(0.f);
		for (int i = 1; i <= kSamples; i++) {
			float f = static_cast<float>(i) / kSamples;
			Node cur = road->GetPoint(f);
			canvas.PutLine(
				FMath::RoundToInt(prev.GetX() * scale), FMath::RoundToInt(prev.GetY() * scale),
				FMath::RoundToInt(cur.GetX() * scale), FMath::RoundToInt(cur.GetY() * scale),
				widthPixels);
			prev = cur;
		}
	}

	// 园区先画、建筑后画——有父园区的建筑footprint严格落在父园区footprint内部，后画的
	// 建筑自然叠在园区上面，不需要额外判断"园区内/外建筑"。
	std::unordered_map<std::string, Color> zoneColors;
	for (const auto& [name, zone] : map->GetZones()) {
		if (!zone) continue;
		Color color = ColorForName(zone->GetName(), zoneColors);
		DrawQuadFootprint(canvas, zone->GetPosX(), zone->GetPosY(), zone->GetSizeX(), zone->GetSizeY(),
			zone->GetRotation(), scale, color);
	}

	std::unordered_map<std::string, Color> buildingColors;
	for (const auto& [name, building] : map->GetBuildings()) {
		if (!building) continue;
		Color color = ColorForName(building->GetName(), buildingColors);
		DrawQuadFootprint(canvas, building->GetPosX(), building->GetPosY(), building->GetSizeX(), building->GetSizeY(),
			building->GetRotation(), scale, color);
	}

	// 需要显式铺轨的线路(route->ShouldInstantiate()，目前是火车)：把每条link的真实轨道几何画在最上层。
	// 多条线路共用同一条路径(同一个TrackPath)只画一次，公交/飞机这类不铺轨的线路不画。
	if (Traffic* traffic = framework->GetTraffic()) {
		canvas.SetColor(20, 20, 20);
		int trackPixels = FMath::Max(1, scale / 2);
		std::unordered_set<const TrackPath*> drawn;
		for (const auto& [routeName, route] : traffic->GetRoutes()) {
			if (!route || !route->ShouldInstantiate()) continue;
			for (const std::shared_ptr<TrackPath>& path : route->GetTrackPaths()) {
				if (!path || !drawn.insert(path.get()).second) continue;
				for (size_t segIndex = 0; segIndex < path->connections.size() && segIndex < path->segments.size(); segIndex++) {
					const Connection* segment = path->connections[segIndex];
					// 没有铺轨资产的段(站内直通连线等)不画，免得和站内铺轨的两段重叠。
					if (!segment || path->segments[segIndex].mesh.empty()) continue;
					constexpr int kSamples = 8;
					Node prev = segment->GetPoint(0.f);
					for (int i = 1; i <= kSamples; i++) {
						Node cur = segment->GetPoint(static_cast<float>(i) / kSamples);
						canvas.PutLine(
							FMath::RoundToInt(prev.GetX() * scale), FMath::RoundToInt(prev.GetY() * scale),
							FMath::RoundToInt(cur.GetX() * scale), FMath::RoundToInt(cur.GetY() * scale),
							trackPixels);
						prev = cur;
					}
				}
			}
		}

		DrawTransitOverlay(canvas, *traffic, scale);
	}
}

void UMapWidget::BlitCanvasToImage() {
	int width = canvas.GetWidth(), height = canvas.GetHeight();
	if (width <= 0 || height <= 0) return;

	if (!texture || texture->GetSizeX() != width || texture->GetSizeY() != height) {
		texture = UTexture2D::CreateTransient(width, height);
		if (!texture) return;
	}

	void* data = texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(data, canvas.GetData(), canvas.GetDataSize());
	texture->GetPlatformData()->Mips[0].BulkData.Unlock();

	texture->UpdateResource();
}

void UMapWidget::ApplyZoomPanToMaterial() {
	if (!dynamicMapMaterial) return;
	dynamicMapMaterial->SetScalarParameterValue(TEXT("UVScale"), 1.f / zoomLevel);
	dynamicMapMaterial->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(uvOffset.X, uvOffset.Y, 0.f, 0.f));
}

void UMapWidget::ClampUVOffset() {
	// uvOffset合法范围是±(0.5-k/(2*zoomLevel))，k=视口/DisplayImage在该轴的尺寸比(贴合视口的轴k=1，
	// cover裁边的轴k<1)。k<1时范围更大，才能拖到被裁到屏幕外的那部分内容。
	// 推导：材质公式textureUV=(screenUV-0.5)*UVScale+0.5+uvOffset，可见screenUV=[0.5-k/2, 0.5+k/2]，令可见textureUV贴着[0,1]两端。
	FVector2D viewportSize = GetCachedGeometry().GetLocalSize();
	FVector2D displaySize = ComputeCoverSize(viewportSize);
	if (displaySize.X <= 0.f || displaySize.Y <= 0.f) return;

	float kx = viewportSize.X / displaySize.X;
	float ky = viewportSize.Y / displaySize.Y;

	float halfRangeX = 0.5f - kx / (2.f * zoomLevel);
	float halfRangeY = 0.5f - ky / (2.f * zoomLevel);

	uvOffset.X = FMath::Clamp(uvOffset.X, -halfRangeX, halfRangeX);
	uvOffset.Y = FMath::Clamp(uvOffset.Y, -halfRangeY, halfRangeY);
}

FReply UMapWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	if (!DisplayImage) return FReply::Handled();

	// 以鼠标当前位置为缩放中心(不是视口正中心)：先算出缩放前
	// 鼠标指着的是贴图上哪个点(textureUV)，再反解缩放后应该有的uvOffset，让这个点缩放
	// 前后始终停在鼠标指针下面不动。推导：材质公式textureUV=(screenUV-0.5)*(1/zoom)+0.5+
	// uvOffset，要求同一个textureUV在新旧zoom下对应同一个screenUV，解出
	// uvOffset_new = uvOffset_old + (screenUV-0.5)*(1/zoomOld-1/zoomNew)。
	FGeometry displayGeometry = DisplayImage->GetCachedGeometry();
	FVector2D localPos = displayGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	FVector2D localSize = displayGeometry.GetLocalSize();
	if (localSize.X <= 0.f || localSize.Y <= 0.f) return FReply::Handled();

	FVector2D screenUV = localPos / localSize;

	float oldZoom = zoomLevel;
	float newZoom = FMath::Clamp(zoomLevel + InMouseEvent.GetWheelDelta() * kZoomStep * zoomLevel, kMinZoom, kMaxZoom);

	uvOffset += (screenUV - FVector2D(0.5f, 0.5f)) * (1.f / oldZoom - 1.f / newZoom);
	zoomLevel = newZoom;

	ClampUVOffset();
	ApplyZoomPanToMaterial();
	return FReply::Handled();
}

FReply UMapWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton) {
		bDragging = true;
		lastDragScreenPos = InMouseEvent.GetScreenSpacePosition();
	}
	return FReply::Handled();
}

FReply UMapWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton) {
		bDragging = false;
	}
	return FReply::Handled();
}

FReply UMapWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	if (bDragging && DisplayImage) {
		FVector2D currentScreenPos = InMouseEvent.GetScreenSpacePosition();
		FVector2D deltaScreen = currentScreenPos - lastDragScreenPos;
		lastDragScreenPos = currentScreenPos;

		FVector2D localSize = DisplayImage->GetCachedGeometry().GetLocalSize();
		if (localSize.X > 0.f && localSize.Y > 0.f) {
			// 屏幕像素位移->DisplayImage本地尺寸占比->按当前zoomLevel换算成贴图UV位移，
			// 缩放越大同样的屏幕拖动距离对应越小的地图距离，手感在任何缩放级别下一致。
			uvOffset.X -= (deltaScreen.X / localSize.X) / zoomLevel;
			uvOffset.Y -= (deltaScreen.Y / localSize.Y) / zoomLevel;
			ClampUVOffset();
			ApplyZoomPanToMaterial();
		}
	}
	return FReply::Handled();
}

FVector2D UMapWidget::ComputeCoverSize(const FVector2D& viewportSize) const {
	// "cover"缩放：按地图真实宽高比(mapGridWidth:mapGridHeight)放大，取
	// viewportSize.X/mapGridWidth和viewportSize.Y/mapGridHeight两个缩放系数里更大的那个，
	// 保证放大后两个方向都至少盖满视口，不留空白——铺不满的那条轴会裁掉一部分到屏幕外，
	// 但ClampUVOffset()按这个尺寸同步放宽了可平移范围，拖拽依然能摸到被裁掉的那部分内容
	// (不是"裁了就永远看不到"，只是初始zoom=1、uvOffset=0时刚好看不到，拖一下就能看到)。
	float coverScale = FMath::Max(
		viewportSize.X / FMath::Max(mapGridWidth, 1),
		viewportSize.Y / FMath::Max(mapGridHeight, 1));
	return FVector2D(mapGridWidth * coverScale, mapGridHeight * coverScale);
}

void UMapWidget::ResizeDisplayImageToCoverViewport() {
	if (!DisplayImage) return;
	UCanvasPanelSlot* slot = Cast<UCanvasPanelSlot>(DisplayImage->Slot);
	if (!slot) return;

	FVector2D viewportSize = GetCachedGeometry().GetLocalSize();
	if (viewportSize.X <= 0.f || viewportSize.Y <= 0.f) return;

	FVector2D displaySize = ComputeCoverSize(viewportSize);

	// 单点锚在Canvas Panel正中心+自身也按中心对齐+零偏移——这块矩形的中心永远在Panel
	// 中心，长宽比不匹配的那条轴上两侧会留一点空白(不会拉伸变形，也不会裁掉任何地图
	// 内容)。
	slot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
	slot->SetAlignment(FVector2D(0.5f, 0.5f));
	slot->SetPosition(FVector2D::ZeroVector);
	slot->SetSize(displaySize);
}

void UMapWidget::UpdatePlayerMarker() {
	if (!PlayerMarker || !DisplayImage) return;

	AForeverFrameworkActor* framework = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	Map* map = framework ? framework->GetMap() : nullptr;
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!map || !pawn) return;

	auto size = map->GetSize();
	if (size.first <= 0 || size.second <= 0) return;

	FVector location = pawn->GetActorLocation() / 1000.f; // UE单位->地图单位(1地图格=1000UE单位)
	FVector2D textureUV(location.X / size.first, location.Y / size.second);

	// 跟材质里"(screenUV-0.5)*UVScale+0.5+UVOffset=textureUV"这条正变换反过来解screenUV，
	// UVScale=1/zoomLevel，所以screenUV=(textureUV-0.5-UVOffset)*zoomLevel+0.5。
	FVector2D screenUV = (textureUV - FVector2D(0.5f, 0.5f) - uvOffset) * zoomLevel + FVector2D(0.5f, 0.5f);

	// PlayerMarker是Canvas Panel的平级子节点，不是DisplayImage的子节点——它的Slot Position
	// 是相对Canvas Panel原点算的，不是相对DisplayImage。DisplayImage现在是居中摆放的矩形
	// (ResizeDisplayImageToCoverViewport，尺寸按地图真实宽高比算，不是硬编码正方形)，不是
	// 贴着Panel左上角，所以这里要自己算一遍DisplayImage左上角相对Panel的偏移，再加上
	// screenUV×这个矩形的实际尺寸，不能直接用DisplayImage的本地坐标系，也不能假设是正方形。
	FVector2D viewportSize = GetCachedGeometry().GetLocalSize();
	FVector2D displaySize = ComputeCoverSize(viewportSize);
	FVector2D displayTopLeft((viewportSize.X - displaySize.X) * 0.5f, (viewportSize.Y - displaySize.Y) * 0.5f);
	FVector2D markerPos = displayTopLeft + screenUV * displaySize;

	if (UCanvasPanelSlot* slot = Cast<UCanvasPanelSlot>(PlayerMarker->Slot)) {
		// Alignment默认(0,0)的话SetPosition摆的是widget左上角，不是中心——这里强制设成
		// (0.5,0.5)，让SetPosition摆的坐标对应widget自己的中心点，箭头图标的中心才会真正
		// 落在玩家所在的那个点上，不是某个角落。
		slot->SetAlignment(FVector2D(0.5f, 0.5f));
		slot->SetPosition(markerPos);
	}

	// 朝向：世界Yaw和Slate屏幕角度的符号/零点约定不一定一致，实现完之后要现场核对箭头转的
	// 方向是否和角色实际朝向一致，不对的话在这里加个负号/90度偏移修正，见MapWidget.md。
	PlayerMarker->SetRenderTransformAngle(pawn->GetActorRotation().Yaw);
}
