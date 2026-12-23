#include "Harbor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Canvas.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
const FVector Launch(0,0,110);
const FVector Beacon(4800,0,1650);
const FVector Pad(11800,0,600);
const FVector Target(8800,0,1650);

template<class T>
T* SkyPart(AActor* Host)
{
    T* Part = NewObject<T>(Host);
    Part->SetMobility(EComponentMobility::Movable);
    Part->RegisterComponent();
    return Part;
}
}

AHarborMode::AHarborMode()
{
    DefaultPawnClass = AHarborPilot::StaticClass();
    HUDClass = AHarborHUD::StaticClass();
}

AHarborPilot::AHarborPilot()
{
    PrimaryActorTick.bCanEverTick = true;
    bUseControllerRotationYaw = true;
    auto* Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
    Arm->SetupAttachment(GetRootComponent());
    Arm->TargetArmLength = 430;
    Arm->SocketOffset = FVector(0,75,85);
    Arm->bUsePawnControlRotation = true;
    CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"))->SetupAttachment(Arm, USpringArmComponent::SocketName);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto Plate = [&](FName Label, FVector Offset, FVector Size)
    {
        auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Label);
        Part->SetupAttachment(GetRootComponent());
        Part->SetStaticMesh(Cube.Object);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetRelativeLocation(Offset);
        Part->SetRelativeScale3D(Size / 100.0);
    };
    Plate(TEXT("Helmet"), {0,0,65}, {33,34,35});
    Plate(TEXT("Body"), {0,0,16}, {36,54,60});
    Plate(TEXT("LeftJet"), {-20,-32,22}, {29,19,68});
    Plate(TEXT("RightJet"), {-20,32,22}, {29,19,68});
    Plate(TEXT("LeftBoot"), {0,-14,-50}, {30,21,72});
    Plate(TEXT("RightBoot"), {0,14,-50}, {30,21,72});
}

void AHarborPilot::BeginPlay()
{
    Super::BeginPlay();
    UWorld* World = GetWorld();
    auto* Sky = World->SpawnActor<AActor>();
    SkyPart<USkyAtmosphereComponent>(Sky);
    auto* Sun = SkyPart<UDirectionalLightComponent>(Sky);
    Sun->SetWorldRotation(FRotator(-32,58,0));
    Sun->SetAtmosphereSunLight(true);
    Sun->SetIntensity(8.f);
    auto* Fill = SkyPart<USkyLightComponent>(Sky);
    Fill->RecaptureSky();

    auto* Mesh = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto Box = [&](FVector Center, FVector Size, FLinearColor Tint)
    {
        auto* Block = World->SpawnActor<AStaticMeshActor>(Center,FRotator::ZeroRotator);
        auto* Surface = Block->GetStaticMeshComponent();
        Surface->SetMobility(EComponentMobility::Movable);
        Surface->SetStaticMesh(Mesh);
        Surface->SetWorldScale3D(Size / 100.0);
        Surface->SetCollisionProfileName(TEXT("BlockAll"));
        if (auto* Paint = Surface->CreateDynamicMaterialInstance(0))
            Paint->SetVectorParameterValue(TEXT("Color"), Tint);
        return Block;
    };
    const FLinearColor Slate(.075f,.14f,.22f);
    const FLinearColor Mint(.05f,.94f,.74f);
    Box({6000,0,-2120},{80000,80000,40},{.015f,.18f,.32f});
    Box({0,0,-1050},{2600,2400,2100},Slate);
    Box(Pad-FVector(0,0,1350),{2600,2600,2700},Slate);
    Box(Pad,{1450,1450,8},Mint);
    FRandomStream Rng(71);
    for (int32 I=-3; I<=8; ++I)
    {
        if (I==3 || I==4) continue; // Shipping channel
        Box({I*2000.,0,-2060},{2000,22000,80},{.065f,.075f,.09f});
        for (int32 J=-5; J<=5; ++J)
        {
            if (J==0) continue;
            const double H = Rng.RandRange(1600,8200);
            FVector Base(I*2000.,J*2100.,-2020);
            Box(Base+FVector(0,0,H/2),{1470,1430,H},Slate*Rng.FRandRange(.6f,2.f));
            Box(Base+FVector(0,0,H-100),{1490,1450,55},Mint);
            Box(Base+FVector(0,0,H+160),{800,850,320},Slate);
        }
    }
    Drone = Box(Target,{430,430,430},{1.f,.08f,.01f});
    ResetPilot();
}

void AHarborPilot::ResetPilot()
{
    auto* Move = GetCharacterMovement();
    Move->StopMovementImmediately();
    Move->SetMovementMode(MOVE_Falling);
    SetActorLocation(Stage==2 ? Beacon : Launch,false,nullptr,ETeleportType::TeleportPhysics);
    if (Stage==2) Move->SetMovementMode(MOVE_Flying);
    if (Controller) Controller->SetControlRotation(FRotator::ZeroRotator);
}

FVector AHarborPilot::Objective() const
{
    return Stage==0 ? Beacon : Stage==1 ? Target : Pad;
}

void AHarborPilot::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC) return;
    auto* Move = GetCharacterMovement();
    auto Down = [PC](FKey Key){ return PC->IsInputKeyDown(Key); };
    auto Tap = [PC](FKey Key){ return PC->WasInputKeyJustPressed(Key); };
    if (Tap(EKeys::R) || Tap(EKeys::Gamepad_Special_Right) || GetActorLocation().Z < -1850)
    {
        ResetPilot();
        return;
    }

    float DX=0, DY=0;
    PC->GetInputMouseDelta(DX,DY);
    FRotator Aim = PC->GetControlRotation();
    Aim.Yaw += DX*.18 + PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX)*140*Dt;
    Aim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch)+DY*.18+
        PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY)*100*Dt,-80.,80.);
    PC->SetControlRotation(Aim);
    if (Tap(EKeys::F) || Tap(EKeys::Gamepad_FaceButton_Top))
    {
        if (Move->IsFlying()) Move->SetMovementMode(MOVE_Falling);
        else
        {
            Move->SetMovementMode(MOVE_Flying);
            Move->Velocity.Z = 700;
        }
    }
    const bool Boost = Down(EKeys::LeftShift) || Down(EKeys::Gamepad_LeftShoulder);
    Move->MaxWalkSpeed = Boost ? 900 : 480;
    Move->MaxFlySpeed = Boost ? 3300 : 1500;
    Move->BrakingDecelerationFlying = 4100;
    Move->MaxAcceleration = 4200;
    const FVector Ahead = FRotator(0,Aim.Yaw,0).Vector();
    AddMovementInput(Ahead,Down(EKeys::W)-Down(EKeys::S)+PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY));
    AddMovementInput(FVector::CrossProduct(FVector::UpVector,Ahead),
        Down(EKeys::D)-Down(EKeys::A)+PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX));
    if (Move->IsFlying())
    {
        AddMovementInput(FVector::UpVector,(Down(EKeys::SpaceBar)||Down(EKeys::Gamepad_FaceButton_Bottom))-
            (Down(EKeys::Q)||Down(EKeys::Gamepad_FaceButton_Right)));
    }
    else if (Tap(EKeys::SpaceBar)||Tap(EKeys::Gamepad_FaceButton_Bottom)) Jump();

    const FVector Here = GetActorLocation();
    if (Stage==0)
    {
        DrawDebugCircle(GetWorld(),Beacon,680,48,FColor::Cyan,false,0,0,22,
            FVector::RightVector,FVector::UpVector,false);
        if (FVector::Dist(Here,Beacon)<680) Stage=1;
    }
    Cooldown -= Dt;
    if (Cooldown<=0 && (Down(EKeys::LeftMouseButton)||Down(EKeys::Gamepad_RightTrigger)))
    {
        Cooldown=.24f;
        FVector Eye;
        FRotator View;
        PC->GetPlayerViewPoint(Eye,View);
        FVector End = Eye+View.Vector()*30000;
        FHitResult Hit;
        FCollisionQueryParams Params;
        Params.AddIgnoredActor(this);
        if (GetWorld()->LineTraceSingleByChannel(Hit,Eye,End,ECC_Visibility,Params))
        {
            End = Hit.ImpactPoint;
            if (Stage==1 && Drone.IsValid() && Hit.GetActor()==Drone.Get())
            {
                Drone->Destroy();
                Stage=2;
            }
        }
        DrawDebugLine(GetWorld(),Here+Ahead*35,End,FColor::Cyan,false,.12f,0,9);
    }
    if (Stage==2 && Move->IsMovingOnGround() && FVector::Dist2D(Here,Pad)<710 &&
        FMath::Abs(Here.Z-Pad.Z-92)<12) Stage=3;
}

void AHarborHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* PC = GetOwningPlayerController();
    auto* Pilot = PC ? Cast<AHarborPilot>(PC->GetPawn()) : nullptr;
    if (!Canvas || !Pilot) return;
    const float X = Canvas->SizeX*.5f, Y = Canvas->SizeY*.5f;
    const FLinearColor Aqua(.12f,1.f,.85f);
    const TCHAR* Goals[] = {TEXT("Fly through the cyan ring"),TEXT("Shoot the orange cube"),
        TEXT("Switch off flight above the mint pad"),TEXT("Landing confirmed  /  Course complete")};
    DrawRect(FLinearColor(0,.015f,.04f,.84f),22,24,420,73);
    DrawText(TEXT("SPIDER ISLAND    /    01    HARBOUR RUN"),Aqua,36,36);
    DrawText(Goals[Pilot->Stage],FLinearColor::White,36,60,nullptr,1.2f);
    DrawLine(X-7,Y,X+7,Y,Aqua,2);
    DrawLine(X,Y-7,X,Y+7,Aqua,2);
    if (Pilot->Stage<3)
    {
        FVector2D Screen;
        const FVector Goal = Pilot->Objective();
        const int32 Meters = FMath::RoundToInt(FVector::Dist(Pilot->GetActorLocation(),Goal)/100.);
        if (PC->ProjectWorldLocationToScreen(Goal,Screen,true))
            DrawText(FString::Printf(TEXT("< %d m >"),Meters),FLinearColor::White,
                FMath::Clamp(float(Screen.X)-30,10.f,X*2-95),FMath::Clamp(float(Screen.Y)-44,100.f,Y*2-70));
        else DrawText(TEXT("Turn around"),Aqua,X-45,Y+36);
    }
    DrawRect(FLinearColor(0,.015f,.04f,.8f),20,Y*2-56,670,36);
    DrawText(TEXT("WASD Move    F Flight    Space Up / Jump    Q Down    Shift Boost    Click Fire    R Retry"),
        FLinearColor::White,32,Y*2-46);
}
