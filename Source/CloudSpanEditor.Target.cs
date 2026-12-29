using UnrealBuildTool;

public class CloudSpanEditorTarget : TargetRules
{
    public CloudSpanEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("CloudSpan");
    }
}
