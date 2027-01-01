#include "Element/AssetElement.h"
#include "Framework/CoreGuard.h"

#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Framework/ForeverFrameworkActor.h"
#include "Framework/ForeverWindowFrameworkComponent.h"
#include "Player/ForeverPlayerController.h"
#include "Player/ForeverCharacter.h"
#include "UI/MeetOptionWidget.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

#include "player/asset.h"

namespace {
	const TCHAR* const kCubePath = TEXT("/Game/Asset/Core/Common/Mesh/Cube.Cube");
}

AAssetElement::AAssetElement() {
	// 可移动物品的流式距离(水平距离，玩家到物品)：40米内生成实体，超过80米把位置写回Core再销毁。
	loadDistance = 4000.f;
	unloadDistance = 8000.f;
	mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = mesh;

	// 带物理模拟+重力，玩家走过去能推动它("PhysicsActor"预设+Movable+SimulatePhysics，
	// 角色侧靠UCharacterMovementComponent默认的bEnablePhysicsInteraction施力，无需额外代码)。
	mesh->SetMobility(EComponentMobility::Movable);
	mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	mesh->SetSimulatePhysics(true);
	mesh->SetEnableGravity(true);
	// 要和房间触发盒产生重叠事件：被推出房间时(EndOverlap)转成不属于任何房间的物品，见ABuildingElement::OnRoomOverlapEnd。
	mesh->SetGenerateOverlapEvents(true);
	// 球体(投掷物)落地后会一直滚：Chaos里球体的滚动阻力几乎为0，角速度默认不衰减。加角阻尼让
	// 滚动逐渐停下来；不加线性阻尼，免得飞行弧线和预览曲线差得更远。
	mesh->SetAngularDamping(3.f);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> cubeFinder(
		TEXT("/Game/Asset/Core/Common/Mesh/Cube.Cube"));
	if (cubeFinder.Succeeded()) {
		mesh->SetStaticMesh(cubeFinder.Object);
	}
}

FModAsset AAssetElement::LoadModel(const UObject* context, const std::string& assetPath, const std::string& animPath) {
	if (assetPath.empty()) return FModAsset::FromStaticMesh(LoadObject<UStaticMesh>(nullptr, kCubePath));
	const FModAsset loaded = UModAssetSubsystem::Load(context, assetPath, animPath, TEXT("物品"));
	return loaded.IsValid() ? loaded : FModAsset::FromStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
}

FTransform AAssetElement::MakeBodyTransform(const UObject* context, const FModAsset& model, const FTransform& modelTransform) {
	if (model.IsStaticMesh()) return modelTransform;
	const FBox bounds = UModAssetSubsystem::GetLocalBounds(context, model);
	const FVector size = (bounds.GetSize() * modelTransform.GetScale3D()).ComponentMax(FVector(1.f));
	return FTransform(modelTransform.GetRotation(), modelTransform.TransformPosition(bounds.GetCenter()), size / 100.f); // Cube边长100cm、中心在原点
}

void AAssetElement::SetupModel(bool bVisualOnly) {
	if (model.IsStaticMesh()) {
		mesh->SetStaticMesh(model.staticMesh);
		return;
	}
	// 方块只管物理：大小和位置由生成方按MakeBodyTransform给好，这里把模型反推回自己的原点和缩放，挂上去跟着动。
	mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, kCubePath));
	mesh->SetVisibility(false);
	mesh->SetCastShadow(false);
	const FBox bounds = UModAssetSubsystem::GetLocalBounds(this, model);
	float scaleX = 1.f, scaleY = 1.f, scaleZ = 1.f;
	asset->GetMeshScale3(scaleX, scaleY, scaleZ);
	const FVector scale(scaleX, scaleY, scaleZ);
	const FQuat rotation = GetActorQuat();
	const FTransform transform(rotation, GetActorLocation() - rotation.RotateVector(bounds.GetCenter() * scale), scale);
	visual = ModProp::Place(this, nullptr, model, transform);
	if (AActor* placed = visual.actor.Get()) {
		if (bVisualOnly) ModProp::MakeVisualOnly(placed);
		placed->AttachToComponent(mesh, FAttachmentTransformRules::KeepWorldTransform);
	}
	else if (UPrimitiveComponent* comp = Cast<UPrimitiveComponent>(visual.component.Get())) {
		if (bVisualOnly) comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		comp->AttachToComponent(mesh, FAttachmentTransformRules::KeepWorldTransform);
	}
}

void AAssetElement::SpawnWarmup(UWorld* world, UStaticMesh* staticMesh, const FVector& location) {
	if (!world) return;
	const FTransform transform(FRotator::ZeroRotator, location);
	AAssetElement* element = world->SpawnActorDeferred<AAssetElement>(AAssetElement::StaticClass(), transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!element) return;
	if (staticMesh) element->mesh->SetStaticMesh(staticMesh);
	element->FinishSpawning(transform);
	element->Destroy(); // 同一帧销毁，不会Tick，也不会和任何东西重叠出游戏效果(生成在很高的地方)
}

void AAssetElement::Init(Asset* inAsset) {
	asset = inAsset;
	if (!asset) return;

	// 缩放不在这里设：本Actor的根就是这个网格组件，缩放由生成方通过SpawnActorDeferred的
	// Transform传入(物理体在BeginPlay时就按这个缩放创建)，见UForeverAssetFrameworkComponent::
	// SpawnWorldAsset。
	model = LoadModel(this, asset->GetAssetPath(), asset->GetAnimPath());
	if (asset->IsFixture()) SetupFixture();
	else SetupModel();
	BuildProximityBox();
}

void AAssetElement::SetupFixture() {
	// Fixture用资产自己指定的碰撞体阻挡；只有非静态模型的Cube占位根是放置包围盒，
	// 它保留下来参与位姿/包围盒计算，但自身不再当阻挡碰撞。
	SetupModel(/*bVisualOnly=*/false);
	mesh->SetSimulatePhysics(false);
	mesh->SetEnableGravity(false);
	if (model.IsStaticMesh()) {
		// 根就是真实网格，继续使用网格资产自己的碰撞。
		return;
	}
	// 骨骼网格/Actor：根Cube只为包围盒/位姿保留，关掉它的碰撞；让模型自己的组件用自身碰撞。
	mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	mesh->SetGenerateOverlapEvents(false);
	if (AActor* VisualActor = visual.actor.Get()) {
		VisualActor->ForEachComponent<UPrimitiveComponent>(true, [](UPrimitiveComponent* Component) {
			if (!Component) return;
			Component->SetSimulatePhysics(false);
			Component->SetEnableGravity(false);
		});
	}
	else if (UPrimitiveComponent* VisualComponent = Cast<UPrimitiveComponent>(visual.component.Get())) {
		VisualComponent->SetSimulatePhysics(false);
		VisualComponent->SetEnableGravity(false);
	}
}

void AAssetElement::BuildProximityBox() {
	if (!asset || !asset->GetScript() || proximityBox) return;

	// 根组件带缩放(meshScale)，子组件的局部尺寸要除掉它，才是世界里120x120x80cm的一圈。
	FVector scale = GetActorScale3D();
	scale.X = FMath::Max(scale.X, 0.01f);
	scale.Y = FMath::Max(scale.Y, 0.01f);
	scale.Z = FMath::Max(scale.Z, 0.01f);

	UBoxComponent* box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
	if (asset->IsFixture()) {
		// 固定物品(床之类)个头大：触发盒取模型包围盒，世界里水平方向各外扩80cm、上下各外扩20cm。
		const FBox bounds = UModAssetSubsystem::GetLocalBounds(this, model);
		box->SetBoxExtent(bounds.GetExtent() + FVector(80.f, 80.f, 20.f) / scale);
		box->SetRelativeLocation(bounds.GetCenter());
		// Fixture根网格现在是Movable(不再藏起来由建筑ISM画)，触发盒也必须Movable才能挂上去。
		box->SetMobility(EComponentMobility::Movable);
	}
	else {
		box->SetBoxExtent(FVector(120.f, 120.f, 80.f) / scale);
	}
	// 只和Pawn通道重叠：回调只认玩家操控的人物(2026-12-19，同VehicleElement/CitizenElement的选项盒)。
	box->SetCollisionProfileName(TEXT("Trigger"));
	box->SetCollisionResponseToAllChannels(ECR_Ignore);
	box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	box->SetupAttachment(RootComponent);
	box->OnComponentBeginOverlap.AddDynamic(this, &AAssetElement::OnOverlapBegin);
	box->OnComponentEndOverlap.AddDynamic(this, &AAssetElement::OnOverlapEnd);
	box->RegisterComponent();
	proximityBox = box;

	assetNameOnly = UTF8_TO_TCHAR(asset->GetName().c_str());
	BakeOptions();
}

void AAssetElement::BakeOptions() {
	if (!asset) return;
	cachedOptions.Reset();
	for (const std::string& option : asset->GetOptions()) {
		cachedOptions.Add(UTF8_TO_TCHAR(option.c_str()));
	}
}

void AAssetElement::ShowOptions() {
	AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0));
	UMeetOptionWidget* meetOption = playerController ? playerController->GetMeetOptionWidget() : nullptr;
	if (!meetOption) return;

	AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	// 先清掉这件资产名下的旧按钮再逐个加，不依赖ReplaceOptions(名下没有按钮时它是空操作)。
	meetOption->RemoveName(assetNameOnly);
	for (int32 idx = 0; idx < cachedOptions.Num(); idx++) {
		meetOption->AddOption(frameworkActor, cachedOptions[idx], assetNameOnly, idx);
	}
}

void AAssetElement::HideOptions() {
	if (AForeverPlayerController* playerController = Cast<AForeverPlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))) {
		if (UMeetOptionWidget* meetOption = playerController->GetMeetOptionWidget()) {
			meetOption->RemoveName(assetNameOnly);
		}
	}
}

void AAssetElement::RefreshOptions() {
	if (!proximityBox || !asset) return;
	BakeOptions();
	SyncOptionsForPlayer();
}

void AAssetElement::SyncOptionsForPlayer() {
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	bPlayerInBox = proximityBox && pawn && Cast<AForeverCharacter>(pawn) && proximityBox->IsOverlappingActor(pawn);
	if (bPlayerInBox && bOptionsAllowed) ShowOptions();
	else HideOptions();
}

void AAssetElement::SetOptionsAllowed(bool bAllowed) {
	if (bOptionsAllowed == bAllowed) return;
	bOptionsAllowed = bAllowed;
	if (!bPlayerInBox) return;
	if (bOptionsAllowed) ShowOptions(); else HideOptions();
}

void AAssetElement::OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult) {
	CORE_BOUNDARY_GUARD_BEGIN("AAssetElement::OnOverlapBegin")
	// 只有玩家当前控制的AForeverCharacter(人物)走近才弹选项，开车经过不算。
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!pawn || OtherActor != pawn || !Cast<AForeverCharacter>(OtherActor)) return;
	bPlayerInBox = true;
	if (bOptionsAllowed) ShowOptions();
	CORE_BOUNDARY_GUARD_END
}

void AAssetElement::OnOverlapEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex) {
	CORE_BOUNDARY_GUARD_BEGIN("AAssetElement::OnOverlapEnd")
	APawn* pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!pawn || OtherActor != pawn || !Cast<AForeverCharacter>(OtherActor)) return;
	bPlayerInBox = false;
	HideOptions();
	CORE_BOUNDARY_GUARD_END
}

void AAssetElement::BeginPlay() {
	Super::BeginPlay();
	// 流式生成时玩家可能已经站在触发盒里：主动刷新一次重叠，补发BeginOverlap(否则要走出去再走回来才弹选项)。
	if (proximityBox) proximityBox->UpdateOverlaps();
}

void AAssetElement::EndPlay(const EEndPlayReason::Type EndPlayReason) {
	// 被捡走/销毁时玩家可能还站在盒里，引擎不一定补发End：主动撤掉屏幕上这件资产的选项。
	if (bPlayerInBox) HideOptions();
	bPlayerInBox = false;
	visual.Destroy();
	asset = nullptr;
	Super::EndPlay(EndPlayReason);
}

void AAssetElement::Launch(const FVector& velocity, AActor* thrower) {
	if (thrower) mesh->IgnoreActorWhenMoving(thrower, true);
	mesh->SetUseCCD(true);
	mesh->SetPhysicsLinearVelocity(velocity);
	// 一次投掷只武装到第一次物理接触：落地/弹开后这个Actor还是同一个，不能把“扔过”变成永久属性，
	// 否则以后轻碰也会碎窗。先清旧绑定，防止重复Launch留下多份。
	bThrownArmed = true;
	mesh->SetNotifyRigidBodyCollision(true);
	mesh->OnComponentHit.RemoveDynamic(this, &AAssetElement::OnThrownHit);
	mesh->OnComponentHit.AddUniqueDynamic(this, &AAssetElement::OnThrownHit);
}

void AAssetElement::OnThrownHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit) {
	if (!bThrownArmed) return;
	// 第一次接触后就解除武装：这一下碰的是窗就碎，不是窗就只是这次投掷已经结束。
	bThrownArmed = false;
	if (mesh) {
		mesh->OnComponentHit.RemoveDynamic(this, &AAssetElement::OnThrownHit);
		mesh->SetNotifyRigidBodyCollision(false);
	}
	// 一碰就碎，不看速度(用户定)。碰到的不是窗时BreakWindowAt什么都不做。
	const AForeverFrameworkActor* frameworkActor = Cast<AForeverFrameworkActor>(
		UGameplayStatics::GetActorOfClass(GetWorld(), AForeverFrameworkActor::StaticClass()));
	UForeverWindowFrameworkComponent* windows = frameworkActor ? frameworkActor->GetWindowFramework() : nullptr;
	// 物理已经把物品弹开了，NormalImpulse的反方向就是它撞过来的方向。
	if (windows && OtherComp) windows->BreakWindowAt(OtherComp, Hit.ImpactPoint, -NormalImpulse);
}
