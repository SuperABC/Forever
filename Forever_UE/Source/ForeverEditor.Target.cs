// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class ForeverEditorTarget : TargetRules
{
	public ForeverEditorTarget( TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V6;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;
		ExtraModuleNames.Add("Forever");
		ExtraModuleNames.Add("ForeverTest"); // Source/Test/UE，自动化测试驱动
		ExtraModuleNames.Add("ForeverTools"); // Source/ForeverTools，只在编辑器里存在的资产制作工具(给Python脚本调)
	}
}
