#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Subsystems/WorldSubsystem.h"
#include "Harbor.generated.h"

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
    int32 Stage = 0;
    FVector Objective() const;
private:
    TWeakObjectPtr<AActor> Drone;
    float Cooldown = 0;
    void ResetPilot();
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
