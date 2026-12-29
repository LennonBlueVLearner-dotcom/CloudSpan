using UnrealBuildTool;

public class SpanWalkway : ModuleRules
{
    public SpanWalkway(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "TwinLatch", "SpanStress" });
    }
}
