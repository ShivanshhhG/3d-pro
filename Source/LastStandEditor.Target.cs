using UnrealBuildTool;

public class LastStandEditorTarget : TargetRules
{
    public LastStandEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V5;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_5;
        ExtraModuleNames.Add("LastStand");
    }
}
