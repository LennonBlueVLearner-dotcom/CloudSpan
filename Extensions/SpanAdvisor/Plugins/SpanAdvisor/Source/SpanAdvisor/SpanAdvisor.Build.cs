using UnrealBuildTool;

public class SpanAdvisor : ModuleRules
{
    public SpanAdvisor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "SpanStress" });
    }
}
