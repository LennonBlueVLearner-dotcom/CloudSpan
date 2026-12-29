using UnrealBuildTool;

public class CloudSpan : ModuleRules
{
    public CloudSpan(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent", "TwinLatch", "SpanStress", "SpanWalkway", "SlateCore", "Slate" });
    }
}
