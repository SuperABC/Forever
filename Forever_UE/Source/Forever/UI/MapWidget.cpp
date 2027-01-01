#include "UI/MapWidget.h"
#include "Player/ForeverPlayerController.h"

#include "Framework/CoreGuard.h"

#include "Components/Image.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Framework/ForeverTimeDilationSubsystem.h"
#include "Framework/ForeverUISubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Fonts/SlateFontInfo.h"

#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverTrafficFrameworkComponent.h"
#include "map/map.h"
#include "map/zone.h"
#include "map/building.h"
#include "map/room.h"
#include "map/roadnet.h"
#include "map/geometry.h"
#include "player/player.h"
#include "common/implement.h"
#include "traffic/traffic.h"
#include "traffic/route.h"
#include "traffic/station.h"

#include <cmath>
#include <unordered_map>
#include <unordered_set>

#undef UpdateResource


namespace {

	// FNV-1a字符串哈希——用来把地形type/园区建筑name映射成固定的色相，同一个名字不管重启
	// 多少次都是同一个颜色，见MapWidget.md"颜色方案"一节。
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

	void SetBrush(Canvas& canvas, Color c, float alpha = 1.f) {
		canvas.SetColor(c.r, c.g, c.b);
		canvas.SetAlpha(alpha);
	}

	const Color kBackground{ 36, 38, 44, 255 };     // 地图外
	const Color kRoad{ 74, 79, 88, 255 };           // 道路(同地图编辑器的ground色)
	const Color kRail{ 20, 20, 20, 255 };
	const Color kRoute{ 255, 196, 0, 255 };         // 导航路线、导航目标高亮
	const Color kHover{ 255, 255, 255, 255 };

	// 这一帧的"地图单位->画布像素"线性变换：px = ox + x*scale，py = oy + y*scale(cover缩放保持宽高比，两轴同一个scale)。
	struct FMapFrame {
		float ox = 0.f, oy = 0.f, scale = 1.f;
		int width = 0, height = 0;
		float X(float x) const { return ox + x * scale; }
		float Y(float y) const { return oy + y * scale; }
		// 地图单位的包围盒(外扩margin像素)和画布有没有交集，没有就不画。
		bool Visible(float minX, float minY, float maxX, float maxY, float marginPixels) const {
			return X(maxX) + marginPixels >= 0.f && X(minX) - marginPixels <= width
				&& Y(maxY) + marginPixels >= 0.f && Y(minY) - marginPixels <= height;
		}
	};

	// 园区/建筑footprint的4个角(地图单位)：Quad中心+尺寸，绕中心转GetRotation()弧度。
	void QuadCorners(float centerX, float centerY, float sizeX, float sizeY, float rotation, float out[8]) {
		const float hx = sizeX * 0.5f, hy = sizeY * 0.5f;
		const float c = std::cos(rotation), s = std::sin(rotation);
		const float local[4][2] = { {-hx,-hy}, {hx,-hy}, {hx,hy}, {-hx,hy} };
		for (int i = 0; i < 4; i++) {
			out[i * 2] = centerX + local[i][0] * c - local[i][1] * s;
			out[i * 2 + 1] = centerY + local[i][0] * s + local[i][1] * c;
		}
	}

	// 画一个footprint：填充+描边(描边颜色/宽度/透明度由参数给)。看不见的跳过。
	void DrawQuad(Canvas& canvas, const FMapFrame& f, const float corners[8], Color fill, float fillAlpha, Color border, float borderWidth) {
		float minX = corners[0], maxX = corners[0], minY = corners[1], maxY = corners[1];
		for (int i = 1; i < 4; i++) {
			minX = FMath::Min(minX, corners[i * 2]); maxX = FMath::Max(maxX, corners[i * 2]);
			minY = FMath::Min(minY, corners[i * 2 + 1]); maxY = FMath::Max(maxY, corners[i * 2 + 1]);
		}
		if (!f.Visible(minX, minY, maxX, maxY, borderWidth)) return;
		float px[10];
		for (int i = 0; i < 4; i++) { px[i * 2] = f.X(corners[i * 2]); px[i * 2 + 1] = f.Y(corners[i * 2 + 1]); }
		if (fillAlpha > 0.f) {
			SetBrush(canvas, fill, fillAlpha);
			canvas.FillPolygon(px, 4);
		}
		if (borderWidth > 0.f) {
			px[8] = px[0]; px[9] = px[1]; // 闭合
			SetBrush(canvas, border);
			canvas.PutPolyline(px, 5, borderWidth);
		}
		canvas.SetAlpha(1.f);
	}

	// 一条连接线(道路/轨道/线路段)按屏幕长度采样成折线画出：直线2个点，曲线大约每3像素一个点；两端补圆头，
	// 相邻的几段(贴边路被切成很多小段)首尾相接时就没有缝。
	void DrawConnection(Canvas& canvas, const FMapFrame& f, const Connection& c, float widthPixels, bool roundCaps, std::vector<float>& scratch) {
		const Node start = c.GetStart(), end = c.GetEnd();
		const std::vector<std::pair<Node, float>> controls = c.GetControls();
		float minX = FMath::Min(start.GetX(), end.GetX()), maxX = FMath::Max(start.GetX(), end.GetX());
		float minY = FMath::Min(start.GetY(), end.GetY()), maxY = FMath::Max(start.GetY(), end.GetY());
		for (const auto& [control, weight] : controls) {
			minX = FMath::Min(minX, control.GetX()); maxX = FMath::Max(maxX, control.GetX());
			minY = FMath::Min(minY, control.GetY()); maxY = FMath::Max(maxY, control.GetY());
		}
		if (!f.Visible(minX, minY, maxX, maxY, widthPixels)) return;
		int samples = 2;
		if (!controls.empty()) samples = FMath::Clamp(FMath::CeilToInt(c.CalcDistance() * f.scale / 3.f) + 1, 2, 200);
		scratch.resize(static_cast<size_t>(samples) * 2);
		for (int i = 0; i < samples; i++) {
			const Node p = i == 0 ? start : (i == samples - 1 ? end : c.GetPoint(static_cast<float>(i) / (samples - 1)));
			scratch[i * 2] = f.X(p.GetX());
			scratch[i * 2 + 1] = f.Y(p.GetY());
		}
		canvas.PutPolyline(scratch.data(), samples, widthPixels);
		if (roundCaps) {
			canvas.FillCircleAA(scratch[0], scratch[1], widthPixels * 0.5f);
			canvas.FillCircleAA(scratch[(samples - 1) * 2], scratch[(samples - 1) * 2 + 1], widthPixels * 0.5f);
		}
	}

	void DrawRoad(Canvas& canvas, const FMapFrame& f, const Road& road, std::vector<float>& scratch) {
		const float width = FMath::Max(1.5f, road.GetTotalWidth() * f.scale);
		DrawConnection(canvas, f, road, width, true, scratch);
	}

	// 路口：各方向的路缘角点按方向角顺序(RoadJunction已经排好)连成多边形填上，路和路之间的夹角处就不会缺一块。
	void DrawJunction(Canvas& canvas, const FMapFrame& f, const RoadJunction& junction) {
		const auto& approaches = junction.GetApproaches();
		if (approaches.size() < 2) return;
		std::vector<float> pts;
		float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
		for (const RoadJunctionApproach& a : approaches) {
			for (const auto& corner : { a.curbRight, a.curbLeft }) {
				pts.push_back(f.X(corner.first));
				pts.push_back(f.Y(corner.second));
				minX = FMath::Min(minX, corner.first); maxX = FMath::Max(maxX, corner.first);
				minY = FMath::Min(minY, corner.second); maxY = FMath::Max(maxY, corner.second);
			}
		}
		if (!f.Visible(minX, minY, maxX, maxY, 2.f)) return;
		canvas.FillPolygon(pts.data(), static_cast<int>(pts.size() / 2));
	}

	// 公共交通叠加层，见MapWidget.md"公共交通"一节：
	// 1) 不铺轨的线路(公交走路网车道、航线走空中连线)按run->piece->connection画细线，每条运行线路一个颜色
	//    (按"线路名#下标"哈希，跨session稳定)；铺轨线路(火车)已经画了真实轨道，不重复画。
	// 2) 站点：白边实心圆，颜色按站点类别(Station::GetStationType())哈希；挂在建筑上的站画大圈、取建筑中心，
	//    贴路站画小圈、取唯一的停靠位。
	void DrawTransitOverlay(Canvas& canvas, const FMapFrame& f, const Traffic& traffic, std::vector<float>& scratch) {
		std::unordered_map<std::string, Color> lineColors;
		const float lineWidth = FMath::Max(1.2f, 0.15f * f.scale);
		for (const auto& [routeName, route] : traffic.GetRoutes()) {
			if (!route || route->ShouldInstantiate()) continue;
			const auto& lines = route->GetLines();
			for (size_t lineIndex = 0; lineIndex < lines.size(); lineIndex++) {
				SetBrush(canvas, Darken(ColorForName(routeName + "#" + std::to_string(lineIndex), lineColors), 0.8f));
				std::unordered_set<const TrackPath*> drawnPaths;
				for (const auto& run : lines[lineIndex].runs) {
					for (const auto& piece : run.pieces) {
						if (!piece.path || !drawnPaths.insert(piece.path.get()).second) continue;
						for (const Connection* segment : piece.path->connections) {
							if (segment) DrawConnection(canvas, f, *segment, lineWidth, true, scratch);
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
			const float radius = FMath::Max(3.f, f.scale * (stationBuilding ? 2.5f : 1.2f));
			if (!f.Visible(x, y, x, y, radius + 3.f)) continue;
			SetBrush(canvas, Color{ 255, 255, 255, 255 });
			canvas.FillCircleAA(f.X(x), f.Y(y), radius + FMath::Max(1.f, radius * 0.2f));
			SetBrush(canvas, ColorForName("station:" + station->GetStationType(), stationColors));
			canvas.FillCircleAA(f.X(x), f.Y(y), radius);
		}
	}

} // namespace

void UMapWidget::NativeConstruct() {
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Collapsed);
	SetIsFocusable(true);

	if (CloseButton) CloseButton->OnClicked.AddDynamic(this, &UMapWidget::HandleCloseButtonClicked);
	if (ClearTargetButton) ClearTargetButton->OnClicked.AddDynamic(this, &UMapWidget::HandleClearTargetClicked);
	if (HomeButton) HomeButton->OnClicked.AddDynamic(this, &UMapWidget::HandleHomeClicked);
	if (WorkplaceButton) WorkplaceButton->OnClicked.AddDynamic(this, &UMapWidget::HandleWorkplaceClicked);
}

AForeverFrameworkActor* UMapWidget::GetFramework() const {
	return Cast<AForeverFrameworkActor>(UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
}

void UMapWidget::NativeTick(const FGeometry& MyGeometry, float DeltaTime) {
	Super::NativeTick(MyGeometry, DeltaTime);
	CORE_BOUNDARY_GUARD_BEGIN("UMapWidget::NativeTick")

	if (GetVisibility() != ESlateVisibility::Visible) return;
	FitDisplayImage();
	UpdatePlayerMarker();

	// 画面只在变了的时候重画：缩放/平移/控件尺寸/悬停/导航目标/导航线版本。
	AForeverFrameworkActor* framework = GetFramework();
	Player* player = framework ? framework->GetPlayer() : nullptr;
	UForeverTrafficFrameworkComponent* traffic = framework ? framework->GetTrafficFramework() : nullptr;
	const FVector2D pixels = MyGeometry.GetLocalSize() * MyGeometry.Scale;
	FRedrawKey key;
	key.width = FMath::RoundToInt(pixels.X);
	key.height = FMath::RoundToInt(pixels.Y);
	key.zoom = zoomLevel;
	key.offset = uvOffset;
	key.hovered = hoveredBuilding;
	key.target = player ? player->GetNavigationTarget().address : std::string();
	key.guideRevision = traffic ? traffic->GetGuideRevision() : 0;
	if (key.width > 0 && key.height > 0 && (!bEverDrawn || !(key == drawnKey))) {
		drawnKey = key;
		bEverDrawn = true;
		RedrawMap(MyGeometry.GetLocalSize());
		BlitCanvasToImage();
	}
	CORE_BOUNDARY_GUARD_END
}

void UMapWidget::WarmUp() {
	CORE_BOUNDARY_GUARD_BEGIN("UMapWidget::WarmUp")
	EnsureResources();
	if (!bTerrainCached || !GEngine || !GEngine->GameViewport) return;
	// 地图控件铺满屏幕：像素尺寸=游戏视口，本地尺寸=像素/DPI缩放。尺寸和真正打开时不一样也没关系，打开时照样按实际尺寸重画。
	FVector2D pixels(0.f, 0.f);
	GEngine->GameViewport->GetViewportSize(pixels);
	const float dpi = UWidgetLayoutLibrary::GetViewportScale(this);
	if (pixels.X < 1.f || pixels.Y < 1.f || dpi <= 0.f) return;
	const double startSeconds = FPlatformTime::Seconds();
	drawnKey = FRedrawKey();
	drawnKey.width = FMath::RoundToInt(pixels.X);
	drawnKey.height = FMath::RoundToInt(pixels.Y);
	RedrawMap(pixels / dpi);
	BlitCanvasToImage();
	UE_LOG(LogTemp, Log, TEXT("UMapWidget::WarmUp: drew %dx%d in %.0f ms"), drawnKey.width, drawnKey.height, (FPlatformTime::Seconds() - startSeconds) * 1000.0);
	CORE_BOUNDARY_GUARD_END
}

FReply UMapWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) {
	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) {
		if (ui->HandleKeyDown(this, InKeyEvent.GetKey())) return FReply::Handled();
	}
	return FReply::Unhandled();
}

void UMapWidget::ToggleMap() {
	if (GetVisibility() == ESlateVisibility::Visible) CloseMap();
	else OpenMap();
}

void UMapWidget::OpenMap() {
	CORE_BOUNDARY_GUARD_BEGIN("UMapWidget::OpenMap")
	if (GetVisibility() == ESlateVisibility::Visible) return;
	UForeverUISubsystem* ui = UForeverUISubsystem::Get(this);
	FForeverUIOpenPolicy policy;
	policy.bBlockWhenPaused = true;
	if (ui && !ui->CanOpen(this, policy)) return;

	EnsureResources();

	SetVisibility(ESlateVisibility::Visible);
	bEverDrawn = false; // 打开时重画一次(关着的时候地图可能变了，比如导航线)
	UpdateFavoriteButtons();

	if (ui) {
		ui->PushPanel(this, EForeverUIInputMode::UIOnly, FForeverTimeReason::Map);
		ui->BindPanelKeys(this, FName(TEXT("ToggleMap")), NAME_None, NAME_None, true, [this]() { CloseMap(); });
	}
	CORE_BOUNDARY_GUARD_END
}

void UMapWidget::CloseMap() {
	if (GetVisibility() != ESlateVisibility::Visible) return;

	SetVisibility(ESlateVisibility::Collapsed);
	CancelDrag();
	if (HasMouseCapture()) FSlateApplication::Get().ReleaseAllPointerCapture(0);
	hoveredBuilding = nullptr;

	if (UForeverUISubsystem* ui = UForeverUISubsystem::Get(this)) ui->RemovePanel(this);
}

void UMapWidget::HandleCloseButtonClicked() {
	CloseMap();
}

void UMapWidget::HandleClearTargetClicked() {
	CORE_BOUNDARY_GUARD_BEGIN("UMapWidget::HandleClearTargetClicked")
	AForeverFrameworkActor* framework = GetFramework();
	Player* player = framework ? framework->GetPlayer() : nullptr;
	if (!player) return;
	player->ClearNavigationTarget();
	if (UForeverTrafficFrameworkComponent* traffic = framework->GetTrafficFramework()) traffic->SyncNavigationTarget();
	CORE_BOUNDARY_GUARD_END
}

void UMapWidget::HandleHomeClicked() {
	NavigateToFavorite(true);
}

void UMapWidget::HandleWorkplaceClicked() {
	NavigateToFavorite(false);
}

std::string UMapWidget::FindFavoriteAddress(bool home) const {
	// 和手机导航app的"收藏"标签同一个请求，规则只在Core一处(populace.cpp GetCitizenRoom)。
	AForeverFrameworkActor* framework = GetFramework();
	if (!framework) return std::string();
	RequestImplement request(framework->GetMap(), framework->GetPopulace(), framework->GetSociety(), framework->GetStory(),
		framework->GetIndustry(), framework->GetTraffic(), framework->GetPlayer());
	if (request.Get(home ? "citizen home" : "citizen workplace", JsonValue(DATA_OBJECT)) != RequestStatus::Ok) return std::string();
	return request.GetResponse()["address"].AsString();
}

void UMapWidget::UpdateFavoriteButtons() {
	CORE_BOUNDARY_GUARD_BEGIN("UMapWidget::UpdateFavoriteButtons")
	if (HomeButton) HomeButton->SetIsEnabled(!FindFavoriteAddress(true).empty());
	if (WorkplaceButton) WorkplaceButton->SetIsEnabled(!FindFavoriteAddress(false).empty());
	CORE_BOUNDARY_GUARD_END
}

void UMapWidget::NavigateToFavorite(bool home) {
	CORE_BOUNDARY_GUARD_BEGIN("UMapWidget::NavigateToFavorite")
	AForeverFrameworkActor* framework = GetFramework();
	Player* player = framework ? framework->GetPlayer() : nullptr;
	const std::string address = FindFavoriteAddress(home);
	if (!player || address.empty()) return;
	// 和点建筑一样：替换当前导航，交通组件立刻重新规划，路线下一帧画出来。
	player->SetNavigationTarget(address);
	if (UForeverTrafficFrameworkComponent* traffic = framework->GetTrafficFramework()) traffic->SyncNavigationTarget();
	CORE_BOUNDARY_GUARD_END
}

void UMapWidget::EnsureResources() {
	if (bTerrainCached) return;
	CacheTerrain();
	if (!bTerrainCached || !DisplayImage || !baseMapMaterial) return;
	dynamicMapMaterial = UMaterialInstanceDynamic::Create(baseMapMaterial, this);
	if (!dynamicMapMaterial) return;
	// 画面已经是屏幕分辨率重画的，材质原样显示。
	dynamicMapMaterial->SetScalarParameterValue(TEXT("UVScale"), 1.f);
	dynamicMapMaterial->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
	if (texture) dynamicMapMaterial->SetTextureParameterValue(TEXT("MapTexture"), texture);
	DisplayImage->SetBrushFromMaterial(dynamicMapMaterial);
}

void UMapWidget::CacheTerrain() {
	AForeverFrameworkActor* framework = GetFramework();
	Map* map = framework ? framework->GetMap() : nullptr;
	if (!map) return;
	auto size = map->GetSize();
	if (size.first <= 0 || size.second <= 0) return;
	mapGridWidth = size.first;
	mapGridHeight = size.second;

	// 颜色由地形mod指定(TerrainMod::SetMapColor)；没有mod的默认地形"plain"用草地绿，其余没指定的退回名字哈希色。
	std::unordered_map<std::string, Color> colorByName;
	for (const auto& [terrainName, appearance] : map->GetTerrainAppearances()) {
		const TerrainMapColor& mapColor = appearance.mapColor;
		if (mapColor.has) colorByName[terrainName] = Color{ mapColor.r, mapColor.g, mapColor.b, 255 };
	}
	if (!colorByName.count("plain")) colorByName["plain"] = Color{ 150, 176, 112, 255 };
	terrainColors.resize(static_cast<size_t>(mapGridWidth) * mapGridHeight);
	for (int y = 0; y < mapGridHeight; y++) {
		for (int x = 0; x < mapGridWidth; x++) {
			terrainColors[static_cast<size_t>(y) * mapGridWidth + x] = ColorForName(map->GetTerrain(x, y), colorByName);
		}
	}
	bTerrainCached = true;
}

void UMapWidget::RedrawMap(const FVector2D& viewSize) {
	AForeverFrameworkActor* framework = GetFramework();
	Map* map = framework ? framework->GetMap() : nullptr;
	if (!map || !bTerrainCached) return;

	const int width = drawnKey.width, height = drawnKey.height;
	if (canvas.GetWidth() != width || canvas.GetHeight() != height) CanvasInit(canvas, width, height);

	// 地图单位->画布像素：先到控件本地坐标(WorldToLocal是线性的)，再乘DPI缩放。
	const float dpi = viewSize.X > 0.f ? width / viewSize.X : 1.f;
	const FVector2D origin = WorldToLocalIn(viewSize, 0.f, 0.f), unit = WorldToLocalIn(viewSize, 1.f, 0.f);
	FMapFrame f;
	f.ox = origin.X * dpi;
	f.oy = origin.Y * dpi;
	f.scale = (unit.X - origin.X) * dpi;
	f.width = width;
	f.height = height;
	if (f.scale <= 0.f) return;

	// 1. 地形：每个像素取所在格子的颜色(和地图编辑器一样是块状的)，整屏一次贴上去。
	std::vector<uint8_t> frame(static_cast<size_t>(width) * height * 4);
	for (int py = 0; py < height; py++) {
		const int cellY = FMath::FloorToInt((py + 0.5f - f.oy) / f.scale);
		uint8_t* row = frame.data() + static_cast<size_t>(py) * width * 4;
		for (int px = 0; px < width; px++) {
			const int cellX = FMath::FloorToInt((px + 0.5f - f.ox) / f.scale);
			const Color c = (cellX >= 0 && cellY >= 0 && cellX < mapGridWidth && cellY < mapGridHeight)
				? terrainColors[static_cast<size_t>(cellY) * mapGridWidth + cellX] : kBackground;
			row[px * 4 + 0] = c.b; row[px * 4 + 1] = c.g; row[px * 4 + 2] = c.r; row[px * 4 + 3] = 255;
		}
	}
	canvas.SetAlpha(1.f);
	canvas.PutRawImage(frame.data(), width, height, 0, 0, width, height);

	std::vector<float> scratch;

	// 2. 大路和路口(路口多边形补齐夹角)。
	SetBrush(canvas, kRoad);
	for (const Road* road : map->GetRoads()) if (road) DrawRoad(canvas, f, *road, scratch);
	for (const RoadJunction* junction : map->GetJunctions()) if (junction) DrawJunction(canvas, f, *junction);

	// 3. 园区，再画园区内部道路和地块里的小路(都在园区/地块里面，后画才不被盖住)，再画建筑。
	std::unordered_map<std::string, Color> zoneColors, buildingColors;
	float corners[8];
	for (const auto& [name, zone] : map->GetZones()) {
		if (!zone) continue;
		const Color color = ColorForName(zone->GetName(), zoneColors);
		QuadCorners(zone->GetPosX(), zone->GetPosY(), zone->GetSizeX(), zone->GetSizeY(), zone->GetRotation(), corners);
		DrawQuad(canvas, f, corners, color, 1.f, Darken(color, 0.6f), 1.f);
	}
	SetBrush(canvas, kRoad);
	for (const auto& [name, zone] : map->GetZones()) {
		if (!zone) continue;
		for (const Road* road : zone->GetInternalRoads()) if (road) DrawRoad(canvas, f, *road, scratch);
	}
	for (const Road* road : map->GetPathRoads()) if (road) DrawRoad(canvas, f, *road, scratch);
	for (const auto& [name, building] : map->GetBuildings()) {
		if (!building) continue;
		const Color color = ColorForName(building->GetName(), buildingColors);
		QuadCorners(building->GetPosX(), building->GetPosY(), building->GetSizeX(), building->GetSizeY(), building->GetRotation(), corners);
		DrawQuad(canvas, f, corners, color, 1.f, Darken(color, 0.6f), 1.f);
	}

	// 4. 铺轨线路(火车)的真实轨道，多条线路共用同一条路径只画一次。两个方向的铁轨都画：双线段的网格只铺在右轨上(左轨mesh为空)，
	// 按有没有网格筛会把左轨漏掉，地图上一会儿画左边一会儿画右边、到处断开(2026-12-21改)。
	if (Traffic* traffic = framework->GetTraffic()) {
		SetBrush(canvas, kRail);
		const float trackWidth = FMath::Max(1.5f, 0.25f * f.scale);
		std::unordered_set<const TrackPath*> drawn;
		for (const auto& [routeName, route] : traffic->GetRoutes()) {
			if (!route || !route->ShouldInstantiate()) continue;
			for (const std::shared_ptr<TrackPath>& path : route->GetTrackPaths()) {
				if (!path || !drawn.insert(path.get()).second) continue;
				for (size_t segIndex = 0; segIndex < path->connections.size() && segIndex < path->segments.size(); segIndex++) {
					const Connection* segment = path->connections[segIndex];
					if (!segment) continue;
					DrawConnection(canvas, f, *segment, trackWidth, true, scratch);
				}
			}
		}
		DrawTransitOverlay(canvas, f, *traffic, scratch);
	}

	// 5. 导航目标高亮：目标是房间时高亮它所在的建筑，建筑就是它自己，园区高亮园区(绿化区没有矩形，只画路线)。
	Player* player = framework->GetPlayer();
	const std::string targetAddress = player ? player->GetNavigationTarget().address : std::string();
	if (!targetAddress.empty()) {
		const Building* targetBuilding = nullptr;
		const Zone* targetZone = nullptr;
		if (const Room* room = map->LocateRoom(targetAddress)) targetBuilding = room->GetParentBuilding();
		else if (const Building* building = map->LocateBuilding(targetAddress)) targetBuilding = building;
		else targetZone = map->LocateZone(targetAddress);
		if (targetBuilding) {
			QuadCorners(targetBuilding->GetPosX(), targetBuilding->GetPosY(), targetBuilding->GetSizeX(), targetBuilding->GetSizeY(), targetBuilding->GetRotation(), corners);
			DrawQuad(canvas, f, corners, kRoute, 0.35f, kRoute, 2.5f);
		}
		else if (targetZone) {
			QuadCorners(targetZone->GetPosX(), targetZone->GetPosY(), targetZone->GetSizeX(), targetZone->GetSizeY(), targetZone->GetRotation(), corners);
			DrawQuad(canvas, f, corners, kRoute, 0.2f, kRoute, 2.5f);
		}
	}

	// 6. 导航路线(交通组件的导航线，UE单位/1000=地图单位)，终点画个圆点。
	if (UForeverTrafficFrameworkComponent* trafficFramework = framework->GetTrafficFramework()) {
		const TArray<FVector>& path = trafficFramework->GetGuidePath();
		if (path.Num() >= 2) {
			scratch.resize(static_cast<size_t>(path.Num()) * 2);
			for (int32 i = 0; i < path.Num(); i++) {
		scratch[i * 2] = f.X(path[i].X / MapGeometry::kMapUnitCm);
		scratch[i * 2 + 1] = f.Y(path[i].Y / MapGeometry::kMapUnitCm);
			}
			const float routeWidth = FMath::Max(3.f, 0.35f * f.scale);
			SetBrush(canvas, Darken(kRoute, 0.55f));
			canvas.PutPolyline(scratch.data(), path.Num(), routeWidth + 2.f); // 深色描边，在浅色地面上也看得清
			SetBrush(canvas, kRoute);
			canvas.PutPolyline(scratch.data(), path.Num(), routeWidth);
			canvas.FillCircleAA(scratch[(path.Num() - 1) * 2], scratch[(path.Num() - 1) * 2 + 1], routeWidth * 1.4f);
		}
	}

	// 7. 鼠标悬停的建筑：白色半透明高亮。
	if (hoveredBuilding) {
		QuadCorners(hoveredBuilding->GetPosX(), hoveredBuilding->GetPosY(), hoveredBuilding->GetSizeX(), hoveredBuilding->GetSizeY(), hoveredBuilding->GetRotation(), corners);
		DrawQuad(canvas, f, corners, kHover, 0.3f, kHover, 2.f);
	}
	canvas.SetAlpha(1.f);
}

void UMapWidget::BlitCanvasToImage() {
	int width = canvas.GetWidth(), height = canvas.GetHeight();
	if (width <= 0 || height <= 0) return;

	if (!texture || texture->GetSizeX() != width || texture->GetSizeY() != height) {
		texture = UTexture2D::CreateTransient(width, height);
		if (!texture) return;
		texture->Filter = TF_Nearest; // 画面和屏幕像素一一对应，不要再插值糊一遍
		texture->UpdateResource();
		if (dynamicMapMaterial) dynamicMapMaterial->SetTextureParameterValue(TEXT("MapTexture"), texture);
		else if (DisplayImage) DisplayImage->SetBrushFromTexture(texture, false);
	}

	// 用UpdateTextureRegions按行距逐行上传。不能改BulkData再UpdateResource：那条路径把数据当成GPU的分块排布，
	// 每8列里第2-3列和第4-5列、每4行里第1、2行会对调，大片同色看不出来，沙滩/海这种台阶边上就出现1~2像素的细条。
	// 数据和区域交给渲染线程，用完在回调里释放。
	const int32 bytes = canvas.GetDataSize();
	uint8* data = new uint8[bytes];
	FMemory::Memcpy(data, canvas.GetData(), bytes);
	FUpdateTextureRegion2D* region = new FUpdateTextureRegion2D(0, 0, 0, 0, width, height);
	texture->UpdateTextureRegions(0, 1, region, width * 4, 4, data, [](uint8* srcData, const FUpdateTextureRegion2D* regions) {
		delete[] srcData;
		delete regions;
	});
}

FVector2D UMapWidget::ComputeCoverSize(const FVector2D& viewportSize) const {
	// "cover"缩放：按地图真实宽高比放大，取两个方向缩放系数里更大的那个，保证两个方向都至少盖满视口；
	// 铺不满的那条轴会裁掉一部分到屏幕外，ClampUVOffset按这个尺寸放宽了可平移范围，拖一下就能看到。
	float coverScale = FMath::Max(
		viewportSize.X / FMath::Max(mapGridWidth, 1),
		viewportSize.Y / FMath::Max(mapGridHeight, 1));
	return FVector2D(mapGridWidth * coverScale, mapGridHeight * coverScale);
}

// 站名：只画在编辑器里起了名字的站(Station::GetCustomName非空)。挂在建筑上的站(火车站/机场)放大到每格>=kStationNameMinScale像素就画，
// 贴路站(公交站)数量多，要放大到每格>=kRoadStationNameMinScale像素才画。位置取法和DrawTransitOverlay画圆圈一致。
int32 UMapWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const {
	int32 layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	CoreGuard::RunBoundary(TEXT("UMapWidget::NativePaint"), [&]() {
	if (GetVisibility() == ESlateVisibility::Collapsed || !bEverDrawn) return layer;
	AForeverFrameworkActor* framework = GetFramework();
	const Traffic* traffic = framework ? framework->GetTraffic() : nullptr;
	if (!traffic) return layer;
	constexpr float kStationNameMinScale = 2.f, kRoadStationNameMinScale = 6.f;
	const FVector2D viewSize = AllottedGeometry.GetLocalSize();
	const float scale = static_cast<float>(WorldToLocalIn(viewSize, 1.f, 0.f).X - WorldToLocalIn(viewSize, 0.f, 0.f).X); // 每格多少个控件本地像素
	if (scale < kStationNameMinScale) return layer;
	FSlateFontInfo font = FCoreStyle::GetDefaultFontStyle("Bold", 11);
	font.OutlineSettings.OutlineSize = 1;
	font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.85f);
	layer++;
	for (const auto& [stationName, station] : traffic->GetStations()) {
		if (!station || !station->IsValid() || station->GetCustomName().empty()) continue;
		const Building* stationBuilding = station->GetBuilding();
		if (!stationBuilding && scale < kRoadStationNameMinScale) continue;
		float x = 0.f, y = 0.f;
		if (stationBuilding) { x = stationBuilding->GetPosX(); y = stationBuilding->GetPosY(); }
		else if (!station->GetStops().empty()) { x = station->GetStops().front().x; y = station->GetStops().front().y; }
		else continue;
		const FVector2D local = WorldToLocalIn(viewSize, x, y);
		if (local.X < -100.f || local.Y < -20.f || local.X > viewSize.X + 20.f || local.Y > viewSize.Y + 20.f) continue;
		const float radius = FMath::Max(3.f, scale * (stationBuilding ? 2.5f : 1.2f)); // 同DrawTransitOverlay里圆圈的半径
		const FVector2D pos(local.X + radius + 4.f, local.Y - 8.f);
		FSlateDrawElement::MakeText(OutDrawElements, layer, AllottedGeometry.ToPaintGeometry(FSlateLayoutTransform(FVector2f(pos))),
			FText::FromString(UTF8_TO_TCHAR(station->GetCustomName().c_str())), font, ESlateDrawEffect::None, FLinearColor::White);
	}
	return layer;
	});
	return layer;
}

FVector2D UMapWidget::WorldToLocal(float x, float y) const {
	return WorldToLocalIn(GetCachedGeometry().GetLocalSize(), x, y);
}

FVector2D UMapWidget::WorldToLocalIn(const FVector2D& viewportSize, float x, float y) const {
	// 虚拟地图矩形(cover尺寸，居中)上的screenUV = (textureUV-0.5-uvOffset)*zoom+0.5，textureUV = 地图单位/地图尺寸。
	const FVector2D displaySize = ComputeCoverSize(viewportSize);
	const FVector2D topLeft((viewportSize.X - displaySize.X) * 0.5f, (viewportSize.Y - displaySize.Y) * 0.5f);
	const FVector2D textureUV(x / FMath::Max(mapGridWidth, 1), y / FMath::Max(mapGridHeight, 1));
	const FVector2D screenUV = (textureUV - FVector2D(0.5f, 0.5f) - uvOffset) * zoomLevel + FVector2D(0.5f, 0.5f);
	return topLeft + screenUV * displaySize;
}

FVector2D UMapWidget::LocalToWorld(const FVector2D& local) const {
	const FVector2D viewportSize = GetCachedGeometry().GetLocalSize();
	const FVector2D displaySize = ComputeCoverSize(viewportSize);
	if (displaySize.X <= 0.f || displaySize.Y <= 0.f) return FVector2D::ZeroVector;
	const FVector2D topLeft((viewportSize.X - displaySize.X) * 0.5f, (viewportSize.Y - displaySize.Y) * 0.5f);
	const FVector2D screenUV = (local - topLeft) / displaySize;
	const FVector2D textureUV = (screenUV - FVector2D(0.5f, 0.5f)) / zoomLevel + FVector2D(0.5f, 0.5f) + uvOffset;
	return FVector2D(textureUV.X * mapGridWidth, textureUV.Y * mapGridHeight);
}

Building* UMapWidget::FindBuildingAt(const FVector2D& world) const {
	AForeverFrameworkActor* framework = GetFramework();
	Map* map = framework ? framework->GetMap() : nullptr;
	if (!map) return nullptr;
	// 点转到建筑自己的坐标系(绕中心转回-rotation)，落在半尺寸以内就是在矩形里；重叠时取面积小的。
	Building* best = nullptr;
	float bestArea = FLT_MAX;
	for (const auto& [name, building] : map->GetBuildings()) {
		if (!building) continue;
		const float dx = world.X - building->GetPosX(), dy = world.Y - building->GetPosY();
		const float c = std::cos(building->GetRotation()), s = std::sin(building->GetRotation());
		const float lx = dx * c + dy * s, ly = -dx * s + dy * c;
		if (FMath::Abs(lx) > building->GetSizeX() * 0.5f || FMath::Abs(ly) > building->GetSizeY() * 0.5f) continue;
		const float area = building->GetSizeX() * building->GetSizeY();
		if (area < bestArea) { bestArea = area; best = building; }
	}
	return best;
}

void UMapWidget::ClampUVOffset() {
	// uvOffset合法范围是±(0.5-k/(2*zoomLevel))，k=视口/虚拟地图矩形在该轴的尺寸比(贴合视口的轴k=1，cover裁边的轴k<1)。
	// 推导：textureUV=(screenUV-0.5)/zoom+0.5+uvOffset，可见screenUV=[0.5-k/2, 0.5+k/2]，令可见textureUV贴着[0,1]两端。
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
	// 以鼠标位置为缩放中心：同一个textureUV在新旧zoom下对应同一个screenUV，
	// 解出uvOffset_new = uvOffset_old + (screenUV-0.5)*(1/zoomOld-1/zoomNew)。
	const FVector2D viewportSize = InGeometry.GetLocalSize();
	const FVector2D displaySize = ComputeCoverSize(viewportSize);
	if (displaySize.X <= 0.f || displaySize.Y <= 0.f) return FReply::Handled();
	const FVector2D topLeft((viewportSize.X - displaySize.X) * 0.5f, (viewportSize.Y - displaySize.Y) * 0.5f);
	const FVector2D localPos = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	const FVector2D screenUV = (localPos - topLeft) / displaySize;

	float oldZoom = zoomLevel;
	float newZoom = FMath::Clamp(zoomLevel + InMouseEvent.GetWheelDelta() * kZoomStep * zoomLevel, kMinZoom, kMaxZoom);

	uvOffset += (screenUV - FVector2D(0.5f, 0.5f)) * (1.f / oldZoom - 1.f / newZoom);
	zoomLevel = newZoom;
	ClampUVOffset();
	return FReply::Handled();
}

FReply UMapWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton) {
		bPressed = true;
		bDragging = false;
		pressScreenPos = lastDragScreenPos = InMouseEvent.GetScreenSpacePosition();
		return FReply::Handled().CaptureMouse(TakeWidget()); // 拖出地图/窗口后仍要收到松开事件
	}
	return FReply::Handled();
}

FReply UMapWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	CORE_BOUNDARY_GUARD_BEGIN("UMapWidget::NativeOnMouseButtonUp")
	if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	const bool bClick = bPressed && !bDragging;
	bPressed = bDragging = false;
	if (!bClick) return FReply::Handled().ReleaseMouseCapture();

	// 点击：点中建筑就把它设成导航目标(替换掉当前导航，交通组件立刻重新规划，路线下一帧画出来)。
	const FVector2D world = LocalToWorld(InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()));
	Building* building = FindBuildingAt(world);
	AForeverFrameworkActor* framework = GetFramework();
	Player* player = framework ? framework->GetPlayer() : nullptr;
	if (building && player) {
		player->SetNavigationTarget(building->GetAddress());
		if (UForeverTrafficFrameworkComponent* traffic = framework->GetTrafficFramework()) traffic->SyncNavigationTarget();
	}
	CORE_BOUNDARY_GUARD_END
	return FReply::Handled().ReleaseMouseCapture();
}

FReply UMapWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) {
	CORE_BOUNDARY_GUARD_BEGIN("UMapWidget::NativeOnMouseMove")
	const FVector2D currentScreenPos = InMouseEvent.GetScreenSpacePosition();
	// 在窗口外松开时松键事件可能收不到：鼠标回来后按钮已经抬起，就当作取消，不能继续平移。
	if ((bPressed || bDragging) && !InMouseEvent.IsMouseButtonDown(EKeys::LeftMouseButton)) {
		CancelDrag();
		return FReply::Handled().ReleaseMouseCapture();
	}
	if (bPressed && !bDragging && FVector2D::Distance(currentScreenPos, pressScreenPos) > kClickSlop) bDragging = true;
	if (bDragging) {
		const FVector2D deltaLocal = InGeometry.AbsoluteToLocal(currentScreenPos) - InGeometry.AbsoluteToLocal(lastDragScreenPos);
		lastDragScreenPos = currentScreenPos;
		const FVector2D displaySize = ComputeCoverSize(InGeometry.GetLocalSize());
		if (displaySize.X > 0.f && displaySize.Y > 0.f) {
			// 本地位移->虚拟地图矩形占比->按当前zoom换算成贴图UV位移，任何缩放下手感一致。
			uvOffset.X -= (deltaLocal.X / displaySize.X) / zoomLevel;
			uvOffset.Y -= (deltaLocal.Y / displaySize.Y) / zoomLevel;
			ClampUVOffset();
		}
		return FReply::Handled();
	}
	// 悬停：鼠标下的建筑变了就重画高亮(NativeTick按hoveredBuilding判断)。
	hoveredBuilding = FindBuildingAt(LocalToWorld(InGeometry.AbsoluteToLocal(currentScreenPos)));
	CORE_BOUNDARY_GUARD_END
	return FReply::Handled();
}

void UMapWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) {
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
	CancelDrag();
}

void UMapWidget::NativeOnFocusLost(const FFocusEvent& InFocusEvent) {
	Super::NativeOnFocusLost(InFocusEvent);
	CancelDrag();
}

void UMapWidget::CancelDrag() {
	bPressed = false;
	bDragging = false;
}

void UMapWidget::FitDisplayImage() {
	if (!DisplayImage) return;
	UCanvasPanelSlot* slot = Cast<UCanvasPanelSlot>(DisplayImage->Slot);
	if (!slot) return;
	// 铺满整个控件：画面本身就是按控件像素尺寸画的。
	slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	slot->SetAlignment(FVector2D::ZeroVector);
	slot->SetOffsets(FMargin(0.f));
}

void UMapWidget::UpdatePlayerMarker() {
	if (!PlayerMarker) return;
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!pawn) return;

	const FVector location = pawn->GetActorLocation() / MapGeometry::kMapUnitCm; // UE单位->地图单位
	const FVector2D markerPos = WorldToLocal(location.X, location.Y);

	if (UCanvasPanelSlot* slot = Cast<UCanvasPanelSlot>(PlayerMarker->Slot)) {
		// Alignment(0.5,0.5)：SetPosition摆的是标记自己的中心点。尺寸固定48像素(贴图T_PlayerArrow是128的，
		// 箭头周围留了白描边和阴影)，不跟着设计器里的值走。
		slot->SetAlignment(FVector2D(0.5f, 0.5f));
		slot->SetAutoSize(false);
		slot->SetSize(FVector2D(kPlayerMarkerSize, kPlayerMarkerSize));
		slot->SetPosition(markerPos);
	}
	PlayerMarker->SetRenderTransformAngle(pawn->GetActorRotation().Yaw);
}
