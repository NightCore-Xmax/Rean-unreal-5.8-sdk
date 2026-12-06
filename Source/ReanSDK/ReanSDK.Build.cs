using UnrealBuildTool;

public class ReanSDK : ModuleRules
{
    public ReanSDK(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "HTTP", "Json", "JsonUtilities", "DeveloperSettings"
        });
    }
}
