using UnrealBuildTool;

public class LastStandEditorTarget : TargetRules
{
    public LastStandEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("LastStand");
    }
}
