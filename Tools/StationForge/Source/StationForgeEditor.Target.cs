using UnrealBuildTool;
public class StationForgeEditorTarget : TargetRules
{
    public StationForgeEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("StationForge");
    }
}
