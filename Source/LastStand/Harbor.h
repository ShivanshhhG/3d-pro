#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Subsystems/WorldSubsystem.h"
#include "Harbor.generated.h"

class UInstancedStaticMeshComponent;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class USkyLightComponent;
class UStaticMeshComponent;

UCLASS()
class AHarborMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AHarborMode();
};

UCLASS()
class AHarborPilot : public ACharacter
{
    GENERATED_BODY()
public:
    AHarborPilot();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    int32 Stage = 0;
    FVector Objective() const;
private:
    TWeakObjectPtr<AActor> Drone;
    float BankAngle=0, AimBlend=0, HeatTime=0, BurstAge=2;
    bool bHeating=false, bContact=false;
    FVector BeamEnd=FVector::ZeroVector, BurstAt=FVector::ZeroVector, SurfaceNormal=FVector::UpVector;
    TWeakObjectPtr<AActor> HeatingTarget;
    void ResetPilot();
    void MakeSuit();
    void PoseSuit(float Delta);
    void BuildDistrict(AActor* Host);
    void AnimateDistrict(float Dt);
    TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> StreetParts;
    bool bDetailedTraffic=false;
    bool bShowRain=false;
    bool bStorm=false;
    void SetStreetLight(bool StormEnabled);
    TWeakObjectPtr<UDirectionalLightComponent> KeySun;
    TWeakObjectPtr<UDirectionalLightComponent> SkyBounce;
    TWeakObjectPtr<UExponentialHeightFogComponent> Haze;
    TWeakObjectPtr<USkyLightComponent> StreetSky;
    TWeakObjectPtr<UStaticMeshComponent> StormShell;
    float StreetClock=0, StreetStep=0;
    void ToggleJets() { bToggleRequested = true; }
    void Retry() { bRetryRequested = true; }
    void Leap() { bJumpRequested = true; }
    bool bToggleRequested=false, bRetryRequested=false, bJumpRequested=false;
    float Gait=0, Lean=0, Stride=0;
    USceneComponent* Spine=nullptr;
    USceneComponent* HeadJoint=nullptr;
    USceneComponent* Arms[2]{};
    USceneComponent* Elbows[2]{};
    USceneComponent* Hips[2]{};
    USceneComponent* Knees[2]{};
    USceneComponent* Boots[2]{};
    USceneComponent* Palms[2]{};
};

UCLASS()
class AHarborHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

// Entry can supply its own game mode in Play In Editor.
UCLASS()
class UHarborStartup : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
