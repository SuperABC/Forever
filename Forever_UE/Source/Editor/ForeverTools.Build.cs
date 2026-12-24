using UnrealBuildTool;

// 只在编辑器里存在的资产制作工具，给无界面的Python脚本(UnrealEditor-Cmd -ExecutePythonScript)调用：
// UE的Python接口做不了的事(改物理资产的碰撞体列表、把外部内容目录挂进编辑器……)用C++包一层暴露出去。
// 不依赖Forever模块，不进发行包。见ForeverTools.md。
public class ForeverTools : ModuleRules
{
	public ForeverTools(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "AssetRegistry", "PhysicsCore", "PhysicsUtilities", "BlueprintGraph", "KismetCompiler", "UMG", "UMGEditor", "SkeletalMeshEditor" });
	}
}
