#include "ForeverKeyBindingSubsystem.h"

#include "Settings/ForeverGameUserSettings.h"

#include "EnhancedInputSubsystems.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

namespace {
	const TCHAR* kMoveActionPath = TEXT("/Game/Blueprint/Player/Input/Actions/IA_Move.IA_Move");
	const TCHAR* kGroupWalk = TEXT("步行");
	const TCHAR* kGroupVehicle = TEXT("载具");
	const TCHAR* kGroupInteract = TEXT("交互");
	const TCHAR* kGroupUI = TEXT("界面");
	const TCHAR* kGroupTest = TEXT("测试");
}

const TArray<UForeverKeyBindingSubsystem::FBindingDefinition>& UForeverKeyBindingSubsystem::GetBindingDefinitions()
{
	// 表的顺序=设置界面"操控"页的顺序。同一个键可以映射到多个动作(比如空格同时是跳跃和手刹)：它们是不同的UInputAction，
	// 分别只在各自的Pawn/Controller上绑定消费，Enhanced Input里不冲突。
	static const TArray<FBindingDefinition> definitions = {
		// 移动：映射到IA_Move(步行角色和载具都绑它)，前后要把值放到Y轴(Swizzle)，后退/左移取反(Negate)，和原来IMC_Default里WASD的修饰一样。
		{ TEXT("MoveForward"), EKeys::W, TEXT("前进"), kGroupWalk, true, true, false },
		{ TEXT("MoveBackward"), EKeys::S, TEXT("后退"), kGroupWalk, true, true, true },
		{ TEXT("MoveLeft"), EKeys::A, TEXT("左移"), kGroupWalk, true, false, true },
		{ TEXT("MoveRight"), EKeys::D, TEXT("右移"), kGroupWalk, true, false, false },
		{ TEXT("Jump"), EKeys::SpaceBar, TEXT("跳跃"), kGroupWalk },
		{ TEXT("Sprint"), EKeys::LeftShift, TEXT("冲刺"), kGroupWalk },
		{ TEXT("ToggleView"), EKeys::V, TEXT("切换视角"), kGroupWalk },
		// 武器：开火(按住连发由全自动武器自己的fireRate判断)/瞄准/换弹/切枪，见AForeverCharacter::SetupPlayerInputComponent。
		{ TEXT("FireWeapon"), EKeys::LeftMouseButton, TEXT("开火"), kGroupWalk },
		{ TEXT("AimWeapon"), EKeys::RightMouseButton, TEXT("瞄准"), kGroupWalk },
		{ TEXT("ReloadWeapon"), EKeys::R, TEXT("换弹"), kGroupWalk },
		{ TEXT("SwitchWeapon1"), EKeys::One, TEXT("切到武器1"), kGroupWalk },
		{ TEXT("SwitchWeapon2"), EKeys::Two, TEXT("切到武器2"), kGroupWalk },
		// 投掷物：短按在身上的投掷物之间切换，长按弹出选择列表，见UForeverThrowableComponent。
		{ TEXT("ThrowItem"), EKeys::Three, TEXT("投掷物"), kGroupWalk },
		// 按住对准物体、松开拿回手上；摆放时X切换跟随朝向/对齐墙壁(R沿用换弹键旋转90°)。
		{ TEXT("PickupAsset"), EKeys::E, TEXT("拿起物品"), kGroupWalk },
		{ TEXT("TogglePlacementAlign"), EKeys::X, TEXT("切换摆放对齐"), kGroupWalk },
		// 载具：都只绑在AVehicleElement上，转成ControlXxx事件，见VehicleElement.md"统一操控"。
		{ TEXT("Handbrake"), EKeys::SpaceBar, TEXT("手刹"), kGroupVehicle },
		// 短按下车，下车点被挡时长按强制下车(AVehicleElement::BindExitInput)。上车走MeetOption选项，不用热键。
		{ TEXT("ExitVehicle"), EKeys::Q, TEXT("下车"), kGroupVehicle },
		// 和MeetOption共用滚轮键，飞机用来增减动力(ControlWheel)。
		{ TEXT("ThrottleUp"), EKeys::MouseScrollUp, TEXT("加动力"), kGroupVehicle },
		{ TEXT("ThrottleDown"), EKeys::MouseScrollDown, TEXT("减动力"), kGroupVehicle },
		// 飞机按住自由环视(视角不自动回正)。
		{ TEXT("FreeLook"), EKeys::C, TEXT("自由环视"), kGroupVehicle },
		// 默认什么都不做，由具体载具决定用途；和开火/瞄准共用鼠标键(那两个只绑在步行角色上)。
		{ TEXT("VehiclePrimary"), EKeys::LeftMouseButton, TEXT("载具主操作"), kGroupVehicle },
		{ TEXT("VehicleSecondary"), EKeys::RightMouseButton, TEXT("载具副操作"), kGroupVehicle },
		// MeetOption对话选项：滚轮上下移动高亮、F确认，转发到AForeverPlayerController持有的MeetOptionWidget。
		// 剧情对话SectionSpeaking的空格推进不走这里(对话期间UIOnly，由它自己的NativeOnKeyDown响应)。
		{ TEXT("MeetOptionUp"), EKeys::MouseScrollUp, TEXT("选项上移"), kGroupInteract },
		{ TEXT("MeetOptionDown"), EKeys::MouseScrollDown, TEXT("选项下移"), kGroupInteract },
		{ TEXT("MeetOptionSelect"), EKeys::F, TEXT("确认选项"), kGroupInteract },
		// 按住显示附近人物头上的信息，见UForeverIdentifyComponent。
		{ TEXT("Identify"), EKeys::MiddleMouseButton, TEXT("识别"), kGroupInteract },
		// 界面类都绑在AForeverPlayerController上(玩家会换着操控不同市民/载具，Controller是换人时不变的对象)。
		{ TEXT("TogglePhone"), EKeys::P, TEXT("手机"), kGroupUI },
		{ TEXT("ToggleInventory"), EKeys::B, TEXT("背包"), kGroupUI },
		// 界面：自己的 ToggleX 开关；ClosePanel 是所有可关闭界面共用的返回/关闭键(默认 Esc)。
		{ TEXT("ToggleMap"), EKeys::M, TEXT("地图"), kGroupUI },
		{ TEXT("ClosePanel"), EKeys::Escape, TEXT("关闭界面"), kGroupUI },
		{ TEXT("TogglePause"), EKeys::Tab, TEXT("暂停"), kGroupUI },
		{ TEXT("ToggleDialogHistory"), EKeys::H, TEXT("对话历史"), kGroupUI },
		// 按住显示鼠标(兜底：鼠标被吞时也能叫出来)，松开恢复。
		{ TEXT("ShowCursor"), EKeys::LeftAlt, TEXT("显示鼠标"), kGroupUI },
		// 测试：随机导航到一个带活动圆的绿化区里的随机一点，见AForeverPlayerController::TestNavigate。
		{ TEXT("TestNavigate"), EKeys::T, TEXT("测试导航"), kGroupTest },
	};
	return definitions;
}

const UForeverKeyBindingSubsystem::FBindingDefinition* UForeverKeyBindingSubsystem::FindDefinition(FName bindingName)
{
	for (const FBindingDefinition& definition : GetBindingDefinitions()) {
		if (definition.name == bindingName) return &definition;
	}
	return nullptr;
}

void UForeverKeyBindingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	moveAction = LoadObject<UInputAction>(nullptr, kMoveActionPath);
	if (!moveAction) {
		UE_LOG(LogTemp, Warning, TEXT("ForeverKeyBindingSubsystem: %s 找不到，移动键不生效。"), kMoveActionPath);
	}
	bindingContext = NewObject<UInputMappingContext>(this);
	for (const FBindingDefinition& definition : GetBindingDefinitions()) {
		if (definition.bMove) continue;
		UInputAction* action = NewObject<UInputAction>(this);
		action->ValueType = EInputActionValueType::Boolean;
		actions.Add(definition.name, action);
	}
	RebuildMappings();
}

void UForeverKeyBindingSubsystem::RebuildMappings()
{
	const UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
	keys.Reset();
	bindingContext->UnmapAll();
	for (const FBindingDefinition& definition : GetBindingDefinitions()) {
		FKey key = definition.defaultKey;
		if (settings) settings->FindKeyOverride(definition.name, key);
		keys.Add(definition.name, key);
		if (!definition.bMove) {
			bindingContext->MapKey(actions.FindRef(definition.name), key);
			continue;
		}
		if (!moveAction) continue;
		FEnhancedActionKeyMapping& mapping = bindingContext->MapKey(moveAction, key);
		if (definition.bSwizzle) mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));
		if (definition.bNegate) mapping.Modifiers.Add(NewObject<UInputModifierNegate>(this));
	}

	// 映射改了要让已经加了这个context的本地玩家重建(菜单里没有本地玩家也不要紧，进游戏时Controller才加context)。
	if (UGameInstance* gameInstance = GetGameInstance()) {
		for (ULocalPlayer* localPlayer : gameInstance->GetLocalPlayers()) {
			if (UEnhancedInputLocalPlayerSubsystem* input = localPlayer ? localPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr) {
				input->RequestRebuildControlMappings();
			}
		}
	}
}

void UForeverKeyBindingSubsystem::SaveAndRebuild()
{
	if (UForeverGameUserSettings* settings = UForeverGameUserSettings::Get()) settings->SaveSettings();
	RebuildMappings();
}

TArray<FForeverKeyBindingInfo> UForeverKeyBindingSubsystem::GetBindings() const
{
	TArray<FForeverKeyBindingInfo> result;
	for (const FBindingDefinition& definition : GetBindingDefinitions()) {
		FForeverKeyBindingInfo info;
		info.name = definition.name;
		info.display = FText::FromString(definition.display);
		info.group = FText::FromString(definition.group);
		info.key = GetKey(definition.name);
		info.defaultKey = definition.defaultKey;
		result.Add(info);
	}
	return result;
}

bool UForeverKeyBindingSubsystem::SetKey(FName bindingName, const FKey& key)
{
	const FBindingDefinition* definition = FindDefinition(bindingName);
	UForeverGameUserSettings* settings = UForeverGameUserSettings::Get();
	if (!definition || !key.IsValid() || !settings) return false;
	if (key == definition->defaultKey) settings->ClearKeyOverride(bindingName); // 改回默认键就不记改动
	else settings->SetKeyOverride(bindingName, key);
	SaveAndRebuild();
	return true;
}

void UForeverKeyBindingSubsystem::ResetKey(FName bindingName)
{
	if (UForeverGameUserSettings* settings = UForeverGameUserSettings::Get()) settings->ClearKeyOverride(bindingName);
	SaveAndRebuild();
}

void UForeverKeyBindingSubsystem::ResetAllKeys()
{
	if (UForeverGameUserSettings* settings = UForeverGameUserSettings::Get()) settings->ClearAllKeyOverrides();
	SaveAndRebuild();
}

UInputAction* UForeverKeyBindingSubsystem::GetAction(FName bindingName) const
{
	if (const TObjectPtr<UInputAction>* found = actions.Find(bindingName)) {
		return *found;
	}

	return nullptr;
}

FKey UForeverKeyBindingSubsystem::GetKey(FName bindingName) const
{
	if (const FKey* found = keys.Find(bindingName)) {
		return *found;
	}

	return EKeys::Invalid;
}
