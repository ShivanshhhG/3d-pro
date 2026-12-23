#include "Harbor.h"
#include "TimerManager.h"
#include "GameFramework/DefaultPawn.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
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
#include "Components/InputComponent.h"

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
    Arm->bUsePawnControlRotation = true;
    CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"))->SetupAttachment(Arm, USpringArmComponent::SocketName);

    Arm->TargetArmLength = 320;
    Arm->SocketOffset = FVector(0,52,59);
}

void AHarborPilot::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindKey(EKeys::F,IE_Pressed,this,&AHarborPilot::ToggleJets);
    Input->BindKey(EKeys::Gamepad_FaceButton_Top,IE_Pressed,this,&AHarborPilot::ToggleJets);
    Input->BindKey(EKeys::SpaceBar,IE_Pressed,this,&AHarborPilot::Leap);
    Input->BindKey(EKeys::Gamepad_FaceButton_Bottom,IE_Pressed,this,&AHarborPilot::Leap);
    Input->BindKey(EKeys::R,IE_Pressed,this,&AHarborPilot::Retry);
    Input->BindKey(EKeys::Gamepad_Special_Right,IE_Pressed,this,&AHarborPilot::Retry);
    Input->BindAxisKey(EKeys::MouseX);
    Input->BindAxisKey(EKeys::MouseY);
    if (auto* PC=Cast<APlayerController>(GetController()))
    {
        PC->SetInputMode(FInputModeGameOnly().SetConsumeCaptureMouseDown(false));
        PC->SetShowMouseCursor(false);
        PC->ResetIgnoreMoveInput();
        PC->ResetIgnoreLookInput();
    }
}

void AHarborPilot::BeginPlay()
{
    Super::BeginPlay();
    MakeSuit();
    UWorld* World = GetWorld();
    auto* Sky = World->SpawnActor<AActor>();
    SkyPart<USkyAtmosphereComponent>(Sky);
    auto* Sun = SkyPart<UDirectionalLightComponent>(Sky);
    Sun->SetWorldRotation(FRotator(-19,145,0));
    Sun->SetAtmosphereSunLight(true);
    Sun->SetIntensity(18.f);
    Sun->SetLightColor(FLinearColor(1.f,.76f,.53f));
    auto* Rim = SkyPart<UDirectionalLightComponent>(Sky);
    Rim->SetWorldRotation(FRotator(-30,-35,0));
    Rim->SetCastShadows(false);
    Rim->SetLightColor(FLinearColor(.52f,.72f,1.f));
    Rim->SetIntensity(4.f);
    auto* Mist = SkyPart<UExponentialHeightFogComponent>(Sky);
    Mist->SetFogDensity(.027f);
    Mist->SetStartDistance(4000.f);
    auto* Fill = SkyPart<USkyLightComponent>(Sky);
    Fill->SetIntensity(1.6f);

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
    // Group the non-colliding details by paint to keep the draw count low.
    auto Batch = [&](FLinearColor Color)
    {
        auto* Parts = NewObject<UInstancedStaticMeshComponent>(Sky);
        Parts->SetMobility(EComponentMobility::Movable);
        Parts->SetStaticMesh(Mesh);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts->SetCastShadow(false);
        Parts->RegisterComponent();
        if (auto* Paint = Parts->CreateDynamicMaterialInstance(0))
            Paint->SetVectorParameterValue(TEXT("Color"),Color);
        return Parts;
    };
    auto* Brass = Batch({1.f,.43f,.09f});
    auto* Steel = Batch({.38f,.46f,.52f});
    auto* Ice = Batch({.08f,.82f,1.f});
    auto* Light = Batch({1.f,.86f,.61f});
    auto* Dark = Batch({.021f,.044f,.073f});
    auto Detail = [](UInstancedStaticMeshComponent* Parts,FVector P,FVector Size,double Yaw=0.)
    {
        Parts->AddInstance(FTransform(FRotator(0,Yaw,0),P,Size/100.),true);
    };
    const FLinearColor Slate(.065f,.13f,.2f);
    const FLinearColor Mint(.04f,.95f,.72f);
    Box({6000,0,-2120},{120000,120000,40},{.018f,.155f,.24f});
    Box({0,0,-1050},{2600,2400,2100},Slate);
    Box(Pad-FVector(0,0,1350),{2600,2600,2700},Slate);
    Box(Pad,{1450,1450,8},Mint);
    for (int32 S : {-1,1})
    {
        Detail(Ice,{0,S*1020.,2},{2520,22,4});
        Detail(Light,Pad+FVector(0,S*210.,7),{660,78,4});
        for (int32 K=0; K<5; ++K)
            Detail(Brass,{300.+K*185,S*86.,4},{215,22,6},S*42.);
    }
    Detail(Light,Pad+FVector(0,0,7),{78,420,4});
    FRandomStream Rng(71);
    for (int32 I=-4; I<=12; ++I)
    {
        if (I==3 || I==4) continue;
        Box({I*2000.,0,-2060},{2000,28000,80},{.054f,.066f,.09f});
        for (int32 K=-6; K<=6; ++K)
        {
            Detail(Light,{I*2000.,K*2100.,-2018},{880,13,3});
            if (K==0) continue;
            const double H = Rng.RandRange(1600,9000);
            const FVector Base(I*2000.,K*2100.,-2020);
            const double Width = Rng.RandRange(950,1470);
            const FVector Top = Base+FVector(0,0,H);
            Box(Base+FVector(0,0,H/2),{Width,1430,H},Slate*Rng.FRandRange(.45f,2.f));
            auto* Accent = Rng.RandRange(0,3)==0 ? Brass : Ice;
            Detail(Accent,Top-FVector(0,0,78),{Width+15,1444,38});
            Box(Top+FVector(0,0,160),{800,850,320},Slate);
            if (I%3==0)
            {
                Detail(Steel,Top+FVector(0,0,620),{28,28,680});
                Detail(Brass,Top+FVector(0,0,970),{36,36,40});
            }
            for (int32 Floor=320; Floor<H-240; Floor+=355)
            {
                Detail(Dark,Base+FVector(0,0,Floor),{Width+6,1436,138});
                for (int32 N=-2; N<=2; ++N)
                {
                    if (Rng.FRand()<.36f)
                        Detail(Rng.FRand()<.6f ? Light : Accent,Base+FVector(0,250.*N,Floor),{Width+10,150,90});
                    if (Rng.FRand()<.35f)
                        Detail(Light,Base+FVector(N*Width*.18,0,Floor),{Width*.13,1440,90});
                }
            }
            for (int32 S : {-1,1})
                Detail(Steel,Base+FVector(S*(Width/2-23),0,H/2),{40,1450,H});
        }
    }
    // Bridge across the channel, well below the flight path.
    Box({7000,0,-1450},{4200,960,128},Slate);
    for (int32 S : {-1,1})
    {
        Detail(Brass,{7000,460.*S,-1360},{4200,24,60});
        for (int32 X : {5600,8400})
            Box({double(X),460.*S,-1050},{145,145,2030},Slate);
        for (int32 K=-14; K<=14; ++K)
        {
            const double Height=280.+K*K*5.;
            Detail(Steel,{7000.+K*100,460.*S,-1340+Height/2},{10,12,Height});
            Detail(Light,{7000.+K*100,460.*S,-1340+Height},{105,18,24});
        }
    }
    for (int32 K=0; K<750; ++K)
        Detail(K%6 ? Ice : Light,{Rng.FRandRange(5050,8940),Rng.FRandRange(-23000,23000),-2097},
            {Rng.FRandRange(16,180),5,2});
    for (int32 K=0; K<32; ++K)
    {
        const double Angle=K*PI/16.;
        Detail(Ice,Beacon+FVector(0,680*FMath::Cos(Angle),680*FMath::Sin(Angle)),{45,50,50});
    }
    Fill->RecaptureSky();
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
    const bool Toggle = bToggleRequested;
    const bool JumpNow = bJumpRequested;
    const bool ResetNow = bRetryRequested;
    bToggleRequested=bJumpRequested=bRetryRequested=false;
    if (ResetNow || GetActorLocation().Z < -1850)
    {
        ResetPilot();
        return;
    }

    float DX=0, DY=0;
    PC->GetInputMouseDelta(DX,DY);
    FRotator Aim = PC->GetControlRotation();
    Aim.Yaw += (Down(EKeys::Right)-Down(EKeys::Left))*105*Dt;
    Aim.Pitch += (Down(EKeys::Up)-Down(EKeys::Down))*75*Dt;
    Aim.Yaw += DX*.18 + PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX)*140*Dt;
    Aim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch)+DY*.18+
        PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY)*100*Dt,-80.,80.);
    PC->SetControlRotation(Aim);
    if (Toggle)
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
    const float Forward = Down(EKeys::W)-Down(EKeys::S)+PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
    const float Right = Down(EKeys::D)-Down(EKeys::A)+PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
    AddMovementInput(Move->IsFlying()? Aim.Vector() : Ahead,Forward);
    AddMovementInput(FVector::CrossProduct(FVector::UpVector,Ahead),Right);
    if (Move->IsFlying())
    {
        AddMovementInput(FVector::UpVector,(Down(EKeys::SpaceBar)||Down(EKeys::Gamepad_FaceButton_Bottom))-
            (Down(EKeys::Q)||Down(EKeys::Gamepad_FaceButton_Right)));
    }
    else if (JumpNow) Jump();
    PoseSuit(Dt);

    const FVector Here = GetActorLocation();
    if (Stage==0)
    {
        DrawDebugCircle(GetWorld(),Beacon,680,48,FColor::Cyan,false,0,0,22,
            FVector::RightVector,FVector::UpVector,false);
        if (FVector::Dist(Here,Beacon)<680) Stage=1;
    }
    Cooldown -= Dt;
    if (Cooldown<=0 && (Down(EKeys::E)||Down(EKeys::LeftMouseButton)||Down(EKeys::Gamepad_RightTrigger)))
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
        DrawDebugLine(GetWorld(),Palms[1]->GetComponentLocation(),End,FColor::Cyan,false,.12f,0,9);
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
    const float Speed = Pilot->GetVelocity().Size()*.036f;
    const bool Airborne = Pilot->GetCharacterMovement()->IsFlying();
    DrawRect(FLinearColor(.01f,.03f,.06f,.86f),X*2-220,24,198,54);
    DrawText(FString::Printf(TEXT("%s    %03d KM/H"),Airborne ? TEXT("FLIGHT") : TEXT("SUIT"),FMath::RoundToInt(Speed)),Aqua,X*2-204,38);
    DrawRect(Aqua,X*2-204,64,165*FMath::Clamp(Speed/119.f,0.f,1.f),3);
    if (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::S) ||
        PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::D))
        DrawText(TEXT("MOVE INPUT"),Aqua,X*2-204,84);
    DrawRect(FLinearColor(0,.015f,.04f,.8f),20,Y*2-56,670,36);
    DrawText(TEXT("WASD Move    F Flight    Space Up / Jump    Q Down    Shift Boost    E / Click Fire    R Retry"),
        FLinearColor::White,32,Y*2-46);
}

void UHarborStartup::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!InWorld.IsGameWorld() || InWorld.GetNetMode()!=NM_Standalone ||
        !InWorld.GetMapName().EndsWith(TEXT("Entry"))) return;
    // Let normal spawning finish first. Only replace the engine fallback.
    InWorld.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this]()
    {
        UWorld* World = GetWorld();
        auto* PC = World->GetFirstPlayerController();
        auto* Mode = World->GetAuthGameMode();
        if (!PC || !Mode || PC->GetPawn<AHarborPilot>()) return;
        if (Mode->GetClass()!=AGameModeBase::StaticClass() && !Mode->IsA<AHarborMode>()) return;
        APawn* Original = PC->GetPawn();
        if (Original && Original->GetClass()!=ADefaultPawn::StaticClass()) return;
        FActorSpawnParameters Options;
        Options.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if (auto* Pilot = World->SpawnActor<AHarborPilot>(Launch,FRotator::ZeroRotator,Options))
        {
            PC->Possess(Pilot);
            PC->SetControlRotation(FRotator::ZeroRotator);
            PC->ClientSetHUD(AHarborHUD::StaticClass());
            if (Original) Original->Destroy();
        }
    }));
}
