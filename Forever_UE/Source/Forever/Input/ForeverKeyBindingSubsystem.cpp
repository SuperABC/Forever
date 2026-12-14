#include "ForeverKeyBindingSubsystem.h"

#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"

const TArray<UForeverKeyBindingSubsystem::FBindingDefinition>& UForeverKeyBindingSubsystem::GetBindingDefinitions()
{
	static const TArray<FBindingDefinition> definitions = {
		{ TEXT("Jump"), EKeys::SpaceBar },
		{ TEXT("ToggleView"), EKeys::V },
		{ TEXT("Sprint"), EKeys::LeftShift },
		// 和"Jump"共用空格键——两者是不同的UInputAction，分别只在各自的Pawn
		// (ACitizenElement/AVehicleElement)上绑定消费，同一个键同时映射到多个动作在
		// Enhanced Input里不冲突，见AVehicleElement::SetupPlayerInputComponent。
		{ TEXT("Handbrake"), EKeys::SpaceBar },
		// 载具系统：驾驶中按Q下车、下车点被挡时长按Q强制下车(AVehicleElement::BindExitInput)，只绑在载具Pawn上
		// （车辆专属，不是全局/不在Controller上）——上车改成MeetOption选"上车"选项，不再
		// 用热键，见ForeverTrafficFrameworkComponent::ApplyEnterVehicle/ExitVehicle。
		{ TEXT("ExitVehicle"), EKeys::Q },
		// MeetOption对话选项UI：滚轮上下移动高亮/F键确认选中，AForeverCharacter::SetupPlayerInputComponent
		// 转发到AForeverPlayerController持有的MeetOptionWidget。
		{ TEXT("MeetOptionUp"), EKeys::MouseScrollUp },
		{ TEXT("MeetOptionDown"), EKeys::MouseScrollDown },
		{ TEXT("MeetOptionSelect"), EKeys::F },
		// 载具滚轮(飞机用来增减动力)：和MeetOption共用滚轮键(同一个键映射多个动作不冲突)，绑在AVehicleElement上，
		// 转成ControlWheel事件，见VehicleElement.md"统一操控"。
		{ TEXT("ThrottleUp"), EKeys::MouseScrollUp },
		{ TEXT("ThrottleDown"), EKeys::MouseScrollDown },
		// 载具C键(飞机用来自由环视：按住时视角不自动回正)：绑在AVehicleElement上，转成ControlFreeLook事件。
		{ TEXT("FreeLook"), EKeys::C },
		// 载具鼠标左键/右键：绑在AVehicleElement上，转成ControlPrimary/ControlSecondary事件，默认什么都不做，
		// 由具体载具(蓝图或C++子类)决定用途。和FireWeapon/AimWeapon共用鼠标键(那两个只绑在步行角色上)。
		{ TEXT("VehiclePrimary"), EKeys::LeftMouseButton },
		{ TEXT("VehicleSecondary"), EKeys::RightMouseButton },
		// 剧情对话SectionSpeaking的空格键推进不走这里：对话期间输入模式是UIOnly，Enhanced Input收不到，
		// 由SectionSpeaking自己的NativeOnKeyDown响应。
		// 手机(Phone)：绑在AForeverPlayerController上而非Pawn上——玩家会换着操控不同市民/载具，
		// Controller是唯一在换人时不变的对象。
		{ TEXT("TogglePhone"), EKeys::P },
		// 背包(Inventory)：和TogglePhone一样绑在Controller上，理由同上。
		{ TEXT("ToggleInventory"), EKeys::B },
		// 武器系统：鼠标左键开火(按住连发交给全自动武器自己的fireRate冷却判断，见
		// UForeverWeaponComponent::TickComponent)/R键换弹/数字键1、2切枪，见
		// AForeverCharacter::SetupPlayerInputComponent。
		{ TEXT("FireWeapon"), EKeys::LeftMouseButton },
		{ TEXT("ReloadWeapon"), EKeys::R },
		{ TEXT("SwitchWeapon1"), EKeys::One },
		{ TEXT("SwitchWeapon2"), EKeys::Two },
		{ TEXT("AimWeapon"), EKeys::RightMouseButton },
		// 识别模式：按住鼠标中键显示附近人物头上的信息，松开退出，见UForeverIdentifyComponent。
		{ TEXT("Identify"), EKeys::MiddleMouseButton },
		// 投掷物：短按3在身上的投掷物之间切换，长按3弹出选择列表，见UForeverThrowableComponent。
		{ TEXT("ThrowItem"), EKeys::Three },
		// 游戏内地图：M开/关(ToggleMap)，Esc只关不开(CloseMap)——跟TogglePhone/
		// ToggleInventory同样的理由绑在Controller上，见AForeverPlayerController::
		// SetupInputComponent、UMapWidget::ToggleMap/CloseMap。
		{ TEXT("ToggleMap"), EKeys::M },
		{ TEXT("CloseMap"), EKeys::Escape },
		// 暂停界面(保存/加载)：Tab开关，理由同上绑在Controller上，见AForeverPlayerController::
		// TogglePause、UPausePanelWidget(界面打开期间关闭键由它自己的NativeOnKeyDown拦)。
		{ TEXT("TogglePause"), EKeys::Tab },
		// 对话历史：H开关，绑在Controller上，见AForeverPlayerController::ToggleDialogHistory、UDialogHistoryWidget
		// (界面打开期间关闭键由它自己的NativeOnKeyDown拦，搜索框打字时不算)。
		{ TEXT("ToggleDialogHistory"), EKeys::H },
		// 按住显示鼠标(兜底：鼠标被吞时也能叫出来)，松开恢复，绑在Controller上，见AForeverPlayerController::BeginShowCursor/EndShowCursor。
		{ TEXT("ShowCursor"), EKeys::LeftAlt },
		// 测试：T随机导航到一个带活动圆的绿化区的随机活动圆里的随机一点，绑在Controller上，见AForeverPlayerController::TestNavigate。
		{ TEXT("TestNavigate"), EKeys::T },
	};
	return definitions;
}

void UForeverKeyBindingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const FString configPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("Resource/Config/KeyBindings.ini"));

	FConfigFile configFile;
	configFile.Read(configPath);
	if (configFile.Num() == 0) {
		UE_LOG(LogTemp, Warning, TEXT("ForeverKeyBindingSubsystem: 未找到按键配置文件 %s,全部按键使用硬编码默认值。"), *configPath);
	}

	BuildDynamicContext(configFile);
}

FKey UForeverKeyBindingSubsystem::ResolveKey(const FConfigFile& configFile, const FBindingDefinition& definition) const
{
	FString keyName;
	if (configFile.GetString(TEXT("KeyBindings"), *definition.name.ToString(), keyName)) {
		const FKey configuredKey{ FName(*keyName) };
		if (configuredKey.IsValid()) {
			return configuredKey;
		}

		UE_LOG(LogTemp, Warning, TEXT("ForeverKeyBindingSubsystem: 动作 %s 的配置键名 \"%s\" 无效,回退到默认键 %s。"),
			*definition.name.ToString(), *keyName, *definition.defaultKey.ToString());
	}

	return definition.defaultKey;
}

void UForeverKeyBindingSubsystem::BuildDynamicContext(const FConfigFile& configFile)
{
	bindingContext = NewObject<UInputMappingContext>(this);

	for (const FBindingDefinition& definition : GetBindingDefinitions()) {
		UInputAction* action = NewObject<UInputAction>(this);
		action->ValueType = EInputActionValueType::Boolean;

		actions.Add(definition.name, action);
		FKey key = ResolveKey(configFile, definition);
		keys.Add(definition.name, key);
		bindingContext->MapKey(action, key);
	}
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
