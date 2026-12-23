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
    if (auto* Storm=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Eclipse.Eclipse")))
    {
        auto* Dome=SkyPart<UStaticMeshComponent>(Sky);
        Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Dome->SetCastShadow(false);
        Dome->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
        Dome->SetWorldScale3D(FVector(6500.));
        Dome->SetMaterial(0,Storm);
        StormShell=Dome;
    }
    auto* Sun = SkyPart<UDirectionalLightComponent>(Sky);
    Sun->SetAtmosphereSunLight(true);
    KeySun=Sun;
    auto* Rim = SkyPart<UDirectionalLightComponent>(Sky);
    Rim->SetCastShadows(false);
    SkyBounce=Rim;
    Haze=SkyPart<UExponentialHeightFogComponent>(Sky);
    StreetSky=SkyPart<USkyLightComponent>(Sky);
    SetStreetLight(false);

    auto* Mesh = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* CityTint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CityTint.CityTint"));
    auto Box = [&](FVector Center, FVector Size, FLinearColor Tint)
    {
        auto* Block = World->SpawnActor<AStaticMeshActor>(Center,FRotator::ZeroRotator);
        auto* Surface = Block->GetStaticMeshComponent();
        Surface->SetMobility(EComponentMobility::Movable);
        Surface->SetStaticMesh(Mesh);
        if (CityTint) Surface->SetMaterial(0,CityTint);
        Surface->SetWorldScale3D(Size / 100.0);
        Surface->SetCollisionProfileName(TEXT("BlockAll"));
        if (auto* Paint = Surface->CreateDynamicMaterialInstance(0))
            Paint->SetVectorParameterValue(TEXT("Color"), Tint);
        return Block;
    };
    // Group the non-colliding details by paint to keep the draw count low.
    auto* Glass = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CityGlass.CityGlass"));
    auto* Lamp = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CityGlow.CityGlow"));
    auto Batch = [&](FLinearColor Color, UMaterialInterface* Finish=nullptr)
    {
        auto* Parts = NewObject<UInstancedStaticMeshComponent>(Sky);
        Parts->SetMobility(EComponentMobility::Movable);
        Parts->SetStaticMesh(Mesh);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts->SetCastShadow(false);
        Parts->RegisterComponent();
        if (Finish || CityTint) Parts->SetMaterial(0,Finish?Finish:CityTint);
        if (auto* Paint = Parts->CreateDynamicMaterialInstance(0))
            Paint->SetVectorParameterValue(TEXT("Color"),Color);
        return Parts;
    };
    auto* Brass = Batch({1.f,.43f,.09f});
    auto* Steel = Batch({.38f,.46f,.52f});
    auto* Ice = Batch({.08f,.82f,1.f});
    auto* Light = Batch({1.f,.86f,.61f});
    auto* Dark = Batch({.024f,.061f,.088f},Glass);
    auto* Frame = Batch({.044f,.055f,.061f});
    auto* Stone = Batch({.33f,.27f,.22f});
    auto* Warm = Batch({1.6f,.84f,.38f},Lamp);
    auto* Cool = Batch({.36f,.65f,.8f},Lamp);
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
    auto* Pavement = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/MarketStone.MarketStone"));
    for (int32 I=-4; I<=12; ++I)
    {
        if (I==3 || I==4) continue;
        auto* RoadBlock=Box({I*2000.,0,-2060},{2000,28000,80},{.054f,.066f,.09f});
        if (Pavement) RoadBlock->GetStaticMeshComponent()->SetMaterial(0,Pavement);
        for (int32 K=-6; K<=6; ++K)
        {
            Detail(Light,{I*2000.,K*2100.,-2018},{880,13,3});
            if (K==0) continue;
            // Vary the street wall, glazing pattern and roof line independently.
            const int32 Style=Rng.RandRange(0,3);
            const double H = 365.*Rng.RandRange(6,26);
            const FVector Base(I*2000.,K*2100.,-2020);
            const bool Avenue = I==-2 || I==-1 || I==1 || I==2 || I==7 || I==8;
            const double Width = Avenue ? 1110 : Rng.RandRange(1090,1580);
            const double Depth = Rng.RandRange(1170,1640);
            const FVector Top = Base+FVector(0,0,H);
            const FLinearColor Cladding[]={{.055f,.47f,.51f},{.81f,.22f,.105f},{.095f,.21f,.56f},{.77f,.63f,.43f}};
            Box(Base+FVector(0,0,H/2),{Width,Depth,H},Cladding[Style]);
            Detail(Steel,Top,{Width+38,Depth+38,36});
            Detail(Dark,Base+FVector(0,0,210),{Width+30,Depth+30,345});
            Detail(Steel,Base+FVector(0,0,411),{Width+105,Depth+105,39});
            const double Step = Style==2 ? 950 : 320;
            Box(Top+FVector(0,0,Step*.5),{Width*.69,Depth*.67,Step},Cladding[Style]);
            if (Style==2)
            {
                Box(Top+FVector(0,0,Step+255),{Width*.38,Depth*.4,510},Slate);
                Detail(Steel,Top+FVector(0,0,Step+960),{28,28,900});
                Detail(Brass,Top+FVector(0,0,Step+1410),{35,35,50});
            }
            else for (int32 Unit=-1; Unit<=1; ++Unit)
            {
                Detail(Steel,Top+FVector(Unit*200.,0,Step+55),{146,214,110});
                Detail(Dark,Top+FVector(Unit*200.,0,Step+112),{115,125,7});
            }
            for (double Floor=650; Floor<H-100; Floor+=365)
            {
                const double Pane = Style==1 ? 174 : 267;
                Detail(Dark,Base+FVector(0,0,Floor),{Width+8,Depth+8,Pane});
                const float Lit=Rng.FRandRange(.06f,.54f);
                for (int32 N=-3; N<=3; ++N)
                {
                    const double X=N*Width/7., Y=N*Depth/7.;
                    if (Rng.FRand()<Lit)
                        Detail(Rng.FRand()<.7f ? Warm : Cool,Base+FVector(0,Y,Floor),{Width+12,Depth/7.-26,Pane-18});
                    if (Rng.FRand()<Lit)
                        Detail(Rng.FRand()<.7f ? Warm : Cool,Base+FVector(X,0,Floor),{Width/7.-26,Depth+12,Pane-18});
                }
            }
            for (int32 N=-3; N<=3; ++N)
            {
                const double Rib=Style==1 ? 53 : 13;
                Detail(Style==1?Stone:Frame,Base+FVector(N*Width/7.+Width/14.,0,H*.5),{Rib,Depth+22,H});
                Detail(Style==1?Stone:Frame,Base+FVector(0,N*Depth/7.+Depth/14.,H*.5),{Width+22,Rib,H});
            }
            for (int32 S : {-1,1})
                Detail(Frame,Base+FVector(S*(Width/2-15),0,H/2),{32,Depth+24,H});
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
    BuildDistrict(Sky);

    Drone = Box(Target,{430,430,430},{1.f,.08f,.01f});
    ResetPilot();
}

void AHarborPilot::SetStreetLight(bool StormEnabled)
{
    bStorm=StormEnabled;
    if (!KeySun.IsValid() || !Haze.IsValid() || !StreetSky.IsValid() || !SkyBounce.IsValid()) return;
    if (StormShell.IsValid()) StormShell->SetVisibility(bStorm);
    // Rake sunlight along the avenues. A cool fill keeps faces readable under the awnings.
    KeySun->SetWorldRotation(bStorm?FRotator(-7,155,0):FRotator(-46,94,0));
    KeySun->SetIntensity(bStorm?4.8f:19.f);
    KeySun->SetLightColor(bStorm?FLinearColor(.58f,1.f,.86f):FLinearColor(1.f,.80f,.59f));
    SkyBounce->SetWorldRotation(FRotator(-25,-55,0));
    SkyBounce->SetLightColor(FLinearColor(.49f,.68f,1.f));
    SkyBounce->SetIntensity(bStorm?2.8f:5.f);
    Haze->SetFogDensity(bStorm?.045f:.021f);
    Haze->SetFogInscatteringColor(bStorm?FLinearColor(.038f,.095f,.11f):FLinearColor(.31f,.49f,.77f));
    Haze->SetStartDistance(4000.f);
    StreetSky->SetIntensity(bStorm?1.6f:1.15f);
    StreetSky->RecaptureSky();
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
    AnimateDistrict(Dt);
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC) return;
    auto* Move = GetCharacterMovement();
    auto Down = [PC](FKey Key){ return PC->IsInputKeyDown(Key); };
    if (auto* Boom=FindComponentByClass<USpringArmComponent>())
    {
        const bool Inspect=Down(EKeys::C);
        Boom->bUsePawnControlRotation=!Inspect;
        Boom->TargetArmLength=Inspect ? 201.f : 320.f;
        Boom->SocketOffset=Inspect ? FVector(0,0,12) : FVector(0,52,59);
        if (Inspect) Boom->SetRelativeRotation(FRotator(0,180,0));
        else if (!Boom->GetRelativeRotation().IsNearlyZero()) Boom->SetRelativeRotation(FRotator::ZeroRotator);
    }
    if (PC->WasInputKeyJustPressed(EKeys::B)) SetStreetLight(!bStorm);
    if (PC->WasInputKeyJustPressed(EKeys::V)) bShowRain=!bShowRain;
    if (PC->WasInputKeyJustPressed(EKeys::G))
    {
        Move->StopMovementImmediately();
        Move->SetMovementMode(MOVE_Falling);
        SetActorLocation(FVector(3290,1140,-1900),false,nullptr,ETeleportType::TeleportPhysics);
        PC->SetControlRotation(FRotator(-2,93,0));
        return;
    }
    const bool Toggle = bToggleRequested;
    const bool JumpNow = bJumpRequested;
    const bool ResetNow = bRetryRequested;
    bToggleRequested=bJumpRequested=bRetryRequested=false;
    if (ResetNow || GetActorLocation().Z < -2070)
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
    DrawText(TEXT("G   Street     B   Day / storm     V   Rain     C   Suit"),Aqua,36,104);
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
