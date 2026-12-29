using UnrealBuildTool;

public class CloudSpanTarget : TargetRules
{
    public CloudSpanTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("CloudSpan");
    }
}
