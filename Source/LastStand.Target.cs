using UnrealBuildTool;

public class LastStandTarget : TargetRules
{
    public LastStandTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("LastStand");
    }
}
