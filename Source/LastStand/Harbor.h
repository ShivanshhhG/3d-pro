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
class UPointLightComponent;
class USkyLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

UCLASS()
class AHarborMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AHarborMode();
};

struct FStreetParticipant
{
    FVector Ground=FVector::ZeroVector;
    FVector Half=FVector::ZeroVector;
    FVector KnockVel=FVector::ZeroVector;
    double Yaw=0, Distance=0, FallPitch=0, FallRoll=0, FallSpin=0, FallFloorZ=-2020.;
    float Life=100, PanicUntil=0, StopUntil=0, FellAt=0;
    bool Person=false, Bike=false, Parked=false, bKnockInit=false;
};

struct FStreetBurst
{
    FVector Centre;
    float Started;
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
    friend class AHarborHUD;
    static constexpr double GateRadius=680.;
    TArray<FStreetParticipant> Crowd;
    TArray<TWeakObjectPtr<USpotLightComponent>> RoadLights;
    int32 Riding=INDEX_NONE, Wallet=100;
    double DriveSpeed=0;
    bool Chauffeur=false;
    FString StreetPrompt;
    void HurtStreet(int32 Id, float Amount, const FVector& Impulse = FVector::ZeroVector);
    bool StreetRay(FVector Eye, FVector Direction, float Dt);
    bool RideInput(APlayerController* PC,float Dt);
    TWeakObjectPtr<AActor> Drone;
    TArray<FStreetBurst> StreetBursts;
    void StartBurst(const FVector& Centre);
    float BankAngle=0, AimBlend=0, HeatTime=0;
    bool bHeating=false, bContact=false;
    FVector BeamEnd=FVector::ZeroVector, SurfaceNormal=FVector::UpVector;
    TWeakObjectPtr<AActor> HeatingTarget;
    void ResetPilot();
    void MakeSuit();
    void PoseSuit(float Delta);
    void BuildLandmarks(AActor* Host);
    void BuildDistrict(AActor* Host);
    void AnimateDistrict(float Dt);
    void AnimateEffects();
    TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> EffectParts;
    TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> StreetParts;
    bool bDetailedTraffic=false;
    bool bSwimming=false;
    bool bShowRain=false;
    bool bStorm=false;
    void SetStreetLight(bool StormEnabled);
    TWeakObjectPtr<UDirectionalLightComponent> KeySun;
    TWeakObjectPtr<UDirectionalLightComponent> SkyBounce;
    TWeakObjectPtr<UExponentialHeightFogComponent> Haze;
    TWeakObjectPtr<USkyLightComponent> StreetSky;
    TWeakObjectPtr<UStaticMeshComponent> SkyDome;
    TWeakObjectPtr<UPointLightComponent> SuitGlow;
    bool bGlbCarCached[4]{};
    FQuat GlbCarRot[4]{FQuat::Identity,FQuat::Identity,FQuat::Identity,FQuat::Identity};
    FVector GlbCarOffset[4]{FVector::ZeroVector,FVector::ZeroVector,FVector::ZeroVector,FVector::ZeroVector};
    double GlbCarScale[4]{1.,1.,1.,1.};
    double GlbHalfW[4]{63.,63.,63.,63.};
    double GlbFrontY[4]{215.,215.,220.,215.};
    double GlbLightZ[4]{62.,62.,68.,62.};
    bool bGlbHumanCached[3]{};
    FQuat GlbHumanRot[3]{FQuat::Identity,FQuat::Identity,FQuat::Identity};
    FVector GlbHumanOffset[3]{FVector::ZeroVector,FVector::ZeroVector,FVector::ZeroVector};
    double GlbHumanScale[3]{1.,1.,1.};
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
private:
    UPROPERTY(Transient)
    TObjectPtr<class UTexture2D> SatelliteMap;
    bool bCheckedMapFile=false;
    bool bShowLiveMap=false;
};

// Entry can supply its own game mode in Play In Editor.
UCLASS()
class UHarborStartup : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
