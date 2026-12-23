using UnrealBuildTool;

public class LastStand : ModuleRules
{
    public LastStand(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "PhysicsCore", "ProceduralMeshComponent", "MeshDescription", "StaticMeshDescription" });
    }
}
