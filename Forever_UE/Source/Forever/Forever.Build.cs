// Copyright Epic Games, Inc. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

public class Forever : ModuleRules
{
	public Forever(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		bEnableExceptions = true;
		bUseRTTI = true;

		// ChaosVehicles：UChaosWheeledVehicleMovementComponent等真实车辆物理组件，见
		// VehicleElement.cpp/.md。PhysicsCore是它的间接依赖，一并保留。
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "UMG", "ProceduralMeshComponent", "Water", "PhysicsCore", "ChaosVehicles", "Niagara" });

		// AIModule/NavigationSystem：市民导航测试用AAIController+UPathFollowingComponent+FNavigationPath
		// （脚本路径，不依赖NavMesh）。
		PrivateDependencyModuleNames.AddRange(new string[] { "AIModule", "NavigationSystem" });

		// 本模块内部按子文件夹(Player/Input/...)组织,没有Public/Private/Classes三段式结构,
		// 把模块根目录加进来才能用"Player/Xxx.h"、"Input/Xxx.h"这种跨子目录相对路径互相include。
		PublicIncludePaths.Add(ModuleDirectory);

		// Dependence/Core 是与UE无关的纯C++城市模拟内核,以独立的VS静态库工程
		// (Source/Framework.sln)编译,产出的.lib在此手动链接进UE模块。
		// 详见仓库根目录 CONVENTIONS.md。
		string LibDir = Path.Combine(ModuleDirectory, "..", "..", "x64", "Release");
		PublicAdditionalLibraries.Add(Path.Combine(LibDir, "Dependence.lib"));
		PublicAdditionalLibraries.Add(Path.Combine(LibDir, "Core.lib"));

		PublicIncludePaths.AddRange(new string[] {
			Path.Combine(ModuleDirectory, "..", "Dependence"),
			Path.Combine(ModuleDirectory, "..", "Core"),
			Path.Combine(ModuleDirectory, "..", "Core", "common"),
		});

		// SectionSpeakingWidget::NativeOnKeyDown直接用到FReply/FKeyEvent（Slate类型，UMG只是
		// 转发/包了一层，不导出符号本身），不链SlateCore会在链接期报FReply构造函数缺符号。
		// DesktopPlatform：ForeverDialogUtils/ForeverConfigBridgeSubsystem用IDesktopPlatform弹原生文件夹/文件选择器。
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "DesktopPlatform" });

		// VorbisAudioDecoder：对话语音的.ogg文件运行时解码(FVorbisAudioInfo)，见Player/ForeverVoiceSubsystem.md。
		PrivateDependencyModuleNames.Add("VorbisAudioDecoder");
		// dr_libs：引擎自带的MP3逐帧解码(FMP3Decoder，WITH_DR_LIBS_MP3)，音乐/语音的.mp3文件用，见Player/ForeverAudioDecode.md。
		PrivateDependencyModuleNames.Add("dr_libs");
		// AudioExtensions：UForeverStreamSoundWave继承USoundWaveProcedural，虚表里有IAudioProxyDataFactory::CreateNewProxyData。
		PrivateDependencyModuleNames.Add("AudioExtensions");

		// MeshDescription/StaticMeshDescription：雨雪粒子的网格是开局时用FMeshDescription现拼的静态网格，见Framework/ForeverWeatherFrameworkComponent.md。
		PrivateDependencyModuleNames.AddRange(new string[] { "MeshDescription", "StaticMeshDescription" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
