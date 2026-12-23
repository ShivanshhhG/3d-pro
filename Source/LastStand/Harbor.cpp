#include "Harbor.h"
#include "StreetMesh.h"
#include "ProceduralMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MetroGrid.h"
#include "ZoneMap.h"
#include "Components/TextRenderComponent.h"
#include "TimerManager.h"
#include "GameFramework/DefaultPawn.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Scene.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/InputComponent.h"

namespace
{
const FVector Launch(-3860,0,-1900);
const FRotator StreetView(-4,79,0);
const FVector Beacon(4800,0,1650);
const FVector Pad(11800,0,600);
const FVector Target(8800,0,1650);
constexpr double SeaLevel=-2100.;

// Render-only underwater slopes let the translucent surface see a depth
// gradient even looking straight down on a vertical quay or a bridge column.
struct FHarborBed
{
    TArray<FVector> Vertices;
    TArray<int32> Triangles;
    void Shelf(FVector2D A,FVector2D B,FVector2D C,FVector2D D,double Drop)
    {
        const int32 I=Vertices.Num();
        Vertices.Emplace(A,SeaLevel-1.);
        Vertices.Emplace(B,SeaLevel-1.);
        Vertices.Emplace(C,SeaLevel-Drop);
        Vertices.Emplace(D,SeaLevel-Drop);
        if (FVector2D::CrossProduct(B-A,C-A)<0.)
            Triangles.Append({I,I+1,I+2,I,I+2,I+3});
        else
            Triangles.Append({I,I+2,I+1,I,I+3,I+2});
    }

    void Pier(double X,double Y,double W,double D)
    {
        const FVector2D Centre(X,Y), Half(W*.5,D*.5);
        const FVector2D Skirt=Half+FVector2D(460,460);
        const FVector2D Corners[]={{-1,-1},{1,-1},{1,1},{-1,1}};
        for (int32 I=0;I<4;++I)
        {
            const FVector2D A=Corners[I], B=Corners[(I+1)%4];
            Shelf(Centre+A*Half,Centre+B*Half,Centre+B*Skirt,Centre+A*Skirt,470.);
        }
    }

    void Build(AActor* Host,UMaterialInterface* Sand)
    {
        auto* Bed=NewObject<UProceduralMeshComponent>(Host);
        Bed->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Bed->SetCanEverAffectNavigation(false);
        Bed->SetCastShadow(false);
        Bed->RegisterComponent();
        TArray<FVector> Normals;
        Normals.Init(FVector::UpVector,Vertices.Num());
        Bed->CreateMeshSection_LinearColor(0,Vertices,Triangles,Normals,TArray<FVector2D>(),
            TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
        if (Sand) Bed->SetMaterial(0,Sand);
    }
};

bool StormRequested()
{
    return FParse::Param(FCommandLine::Get(),TEXT("HarborStorm"));
}

void GradeDaylight(FPostProcessSettings& Grade)
{
    // Fixed exposure keeps an HDR beam or a turn toward the sun from dimming
    // the unlit cel artwork. Keep Unreal's filmic tone mapper and shoulder.
    Grade.bOverride_AutoExposureMethod=true;
    Grade.AutoExposureMethod=AEM_Manual;
    Grade.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    Grade.AutoExposureApplyPhysicalCameraExposure=false;
    Grade.bOverride_AutoExposureBias=true;
    Grade.AutoExposureBias=0.f;
    Grade.bOverride_FilmSlope=true;
    Grade.FilmSlope=.84f;
    Grade.bOverride_FilmToe=true;
    Grade.FilmToe=.48f;
    Grade.bOverride_FilmShoulder=true;
    Grade.FilmShoulder=.29f;
    Grade.bOverride_BloomIntensity=true;
    Grade.BloomIntensity=.36f;
    Grade.bOverride_BloomThreshold=true;
    Grade.BloomThreshold=1.08f;
    Grade.bOverride_ColorOffsetShadows=true;
    Grade.ColorOffsetShadows=FVector4(.009,.015,.026,0.);
    Grade.bOverride_ColorSaturationHighlights=true;
    Grade.ColorSaturationHighlights=FVector4(1.04,1.01,1.,1.14);
    Grade.bOverride_ColorGainHighlights=true;
    Grade.ColorGainHighlights=FVector4(1.035,1.015,.985,1.);
    Grade.bOverride_MotionBlurAmount=true;
    Grade.MotionBlurAmount=.13f;
}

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
    SkyDome=SkyPart<UStaticMeshComponent>(Sky);
    SkyDome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SkyDome->SetCastShadow(false);
    SkyDome->SetReceivesDecals(false);
    SkyDome->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    SkyDome->SetWorldLocation(FVector(150000,0,0));
    SkyDome->SetWorldScale3D(FVector(14500.));
    auto* Sun = SkyPart<UDirectionalLightComponent>(Sky);
    Sun->SetForwardShadingPriority(1);
    Sun->SetAtmosphereSunLight(true);
    Sun->SetAtmosphereSunLightIndex(0);
    KeySun=Sun;
    auto* Rim = SkyPart<UDirectionalLightComponent>(Sky);
    Rim->SetForwardShadingPriority(0);
    Rim->SetAtmosphereSunLight(false);
    Rim->SetCastShadows(false);
    SkyBounce=Rim;
    Haze=SkyPart<UExponentialHeightFogComponent>(Sky);
    StreetSky=SkyPart<USkyLightComponent>(Sky);
    SetStreetLight(StormRequested());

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
    auto* Sea=Box({150000,0,SeaLevel-20},{640000,660000,40},{.018f,.155f,.24f});
    Sea->GetStaticMeshComponent()->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
    Sea->GetStaticMeshComponent()->SetCastShadow(false);
    Sea->GetStaticMeshComponent()->SetTranslucentSortPriority(-1);
    if (auto* Tide=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Tide.Tide")))
        Sea->GetStaticMeshComponent()->SetMaterial(0,Tide);
    FHarborBed Bed;
    auto* SandScan=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Dunes.Dunes"));
    auto* Seafloor=Box({150000,0,SeaLevel-960.},{640000,660000,20},{.05f,.18f,.23f});
    Seafloor->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Seafloor->GetStaticMeshComponent()->SetCastShadow(false);
    if (SandScan) Seafloor->GetStaticMeshComponent()->SetMaterial(0,SandScan);
    Bed.Shelf({5000,-14000},{5000,14000},{5900,14000},{5900,-14000},630.);
    Bed.Shelf({9000,-14000},{9000,14000},{8100,14000},{8100,-14000},630.);
    for (double Bank : {ZoneSix::WestBank,ZoneSix::EastBank})
    {
        const double Toe=Bank+(Bank==ZoneSix::WestBank?1900.:-1900.);
        Bed.Shelf({Bank,-ZoneSix::Limit},{Bank,ZoneSix::Limit},{Toe,ZoneSix::Limit},{Toe,-ZoneSix::Limit},840.);
    }
    // Keep the central street open underneath the flight course.
    Box(Pad-FVector(0,0,60),{2600,2400,120},Slate);
    Box(Pad,{1450,1450,8},Mint);
    for (int32 S : {-1,1})
    {
        Box({11800,S*915.,-770},{800,310,2500},Slate);
        Detail(Light,Pad+FVector(0,S*210.,7),{660,78,4});
    }
    Detail(Light,Pad+FVector(0,0,7),{78,420,4});
    FRandomStream Rng(71);
    auto* Brickwork=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Masonry.Masonry"));
    auto* Pavement = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/HarborRain.HarborRain"));
    auto* CurtainGlass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CurtainGlass.CurtainGlass"));
    auto* Panes=Batch(FLinearColor::White,CurtainGlass);
    for (int32 I=-4; I<=12; ++I)
    {
        if (I==3 || I==4) continue;
        auto* RoadBlock=Box({I*2000.,0,-2060},{2000,28000,80},{.054f,.066f,.09f});
        if (Pavement) RoadBlock->GetStaticMeshComponent()->SetMaterial(0,Pavement);
        for (int32 K=-6; K<=6; ++K)
        {
            if (K==0) continue;
            // Vary the street wall, glazing pattern and roof line independently.
            const int32 Style=Rng.RandRange(0,3);
            const double H = 365.*Rng.RandRange(6,26);

            const bool Avenue = I==-2 || I==-1 || I==1 || I==2 || I==7 || I==8;
            const double Setback=(I==-2 || I==1 || I==7)?-600.:600.;
            const FVector Base(I*2000.+(Avenue?Setback:0.),K*2100.,-2020);
            const double Width = Avenue ? 1110 : Rng.RandRange(1090,1420);
            const double Depth = Rng.RandRange(1170,1640);
            const FVector Top = Base+FVector(0,0,H);
            const FLinearColor Cladding[]={{.055f,.47f,.51f},{.81f,.22f,.105f},{.095f,.21f,.56f},{.77f,.63f,.43f}};
            auto* FacadeBlock=Box(Base+FVector(0,0,H/2),{Width,Depth,H},Cladding[Style]);
            if (Brickwork && (Avenue || Style==1)) FacadeBlock->GetStaticMeshComponent()->SetMaterial(0,Brickwork);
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
                Detail(Panes,Base+FVector(0,0,Floor),{Width+8,Depth+8,Pane});
                const float Lit=Rng.FRandRange(.02f,.09f);
                for (int32 N=-3; N<=3; ++N)
                {
                    const double X=N*Width/7., Y=N*Depth/7.;
                    if (Rng.FRand()<Lit)
                        Detail(Rng.FRand()<.7f ? Warm : Cool,Base+FVector(0,Y,Floor),{Width+12,Depth/7.-26,Pane-18});
                    if (Rng.FRand()<Lit)
                        Detail(Rng.FRand()<.7f ? Warm : Cool,Base+FVector(X,0,Floor),{Width/7.-26,Depth+12,Pane-18});
                }
            }
            // Seven window bays have six interior dividers. A full-depth rib
            // at the seventh boundary would cover the entire outer wall.
            for (int32 N=-3; N<3; ++N)
            {
                const double Rib=Style==1 ? 53 : 13;
                Detail(Style==1?Stone:Frame,Base+FVector(N*Width/7.+Width/14.,0,H*.5),{Rib,Depth+22,H});
                Detail(Style==1?Stone:Frame,Base+FVector(0,N*Depth/7.+Depth/14.,H*.5),{Width+22,Rib,H});
            }
            for (int32 SX : {-1,1})
            for (int32 SY : {-1,1})
                Detail(Frame,Base+FVector(SX*(Width/2-5),SY*(Depth/2-5),H/2),{32,32,H});
        }
    }
    // Bridge across the channel, well below the flight path.
    Box({7000,0,-2036},{4000,960,32},Slate);
    for (int32 K=-6;K<=6;++K)
        Detail(Stone,{7000.+K*300,0,-2019},{164,10,2});
    for (int32 S : {-1,1})
    {
        Box({7000,460.*S,-1965},{4000,24,110},Slate);
        Detail(Brass,{7000,460.*S,-1906},{4000,29,9});
        for (double X : {5600.,8400.})
        {
            Box({X,460.*S,-1545},{145,145,3020},Slate);
            Bed.Pier(X,460.*S,145,145);
        }
        for (int32 K=-14; K<=14; ++K)
        {
            const double Height=845.+K*K*5.;
            Detail(Steel,{7000.+K*100,460.*S,-1900+Height/2},{10,12,Height});
            Detail(Light,{7000.+K*100,460.*S,-1900+Height},{105,18,24});
        }
    }
    // West shore. Keep the beach walkable down to the tide line.
    Box({-17700,0,-2090},{17400,28000,140},Slate);
    auto* BeachTop=Box({-27900,0,-2110},{3000,28000,160},{.81f,.53f,.29f});
    auto* BeachEdge=Box({-29996,0,-2135},{1203,28000,140},{.63f,.37f,.19f});
    BeachEdge->SetActorRotation(FVector(1200.,0.,70.).Rotation());
    Bed.Shelf({-30600,-14000},{-30600,14000},{-34700,14000},{-34700,-14000},810.);
    if (SandScan)
        for (auto* Shelf : {BeachTop,BeachEdge}) Shelf->GetStaticMeshComponent()->SetMaterial(0,SandScan);
    auto* Clay=Batch({.36f,.07f,.044f});
    auto* Indigo=Batch({.04f,.08f,.16f});
    auto* Turf=Batch({.036f,.19f,.11f});
    for(int32 Lane=0;Lane<3;++Lane)
    {
        const double RoadX=-14400.-Lane*5600.;
        if (Pavement)
        {
            auto* Drive=Box({RoadX,0,-2027},{1360,28000,16},Slate);
            Drive->GetStaticMeshComponent()->SetMaterial(0,Pavement);
        }
        for(int32 K=-27;K<=27;++K)
            Detail(Stone,{RoadX,K*500.,-2018},{10,220,1});
        for(double Side : {-1.,1.})
            Detail(Stone,{RoadX+Side*680,0,-2016},{21,28000,8});
    }
    // A continuous promenade through all three residential streets.
    auto* Boulevard=Box({-17700,0,-2025},{17400,980,18},Slate);
    if (Pavement) Boulevard->GetStaticMeshComponent()->SetMaterial(0,Pavement);
    for(double Side : {-1.,1.})
    {
        Detail(Stone,{-17700,Side*475,-2014},{17400,22,5});
        for(int32 K=0; K<10; ++K)
        {
            const FVector Post(-9640.-K*1770,Side*525,-2020);
            Detail(Frame,Post+FVector(0,0,155),{13,13,310});
            Detail(Warm,Post+FVector(0,0,312),{33,33,57});
            Detail(Brass,Post+FVector(0,0,345),{46,46,9});
        }
    }
    for(double Junction : {-4650.,-9700.,-20500.,3650.})
    {
        Detail(Frame,{Junction,385,-1870},{13,13,300});
        Detail(Indigo,{Junction,385,-1740},{14,330,82});
        Detail(Brass,{Junction,385,-1696},{17,340,7});
        for(double Facing : {-1.,1.})
        {
            auto* Board=NewObject<UTextRenderComponent>(Sky);
            Board->SetText(FText::FromString(Facing>0?TEXT("WEST BEACH"):TEXT("EAST BRIDGE")));
            Board->SetWorldSize(35.f);
            Board->SetHorizontalAlignment(EHTA_Center);
            Board->SetVerticalAlignment(EVRTA_TextCenter);
            Board->SetWorldLocationAndRotation({Junction+Facing*9,385,-1740},FRotator(0,Facing>0?0:180,0));
            Board->RegisterComponent();
        }
    }
    for(int32 Row=0;Row<3;++Row)
    for(int32 Lot=-4;Lot<=4;++Lot)
    {
        const bool Villa=Row==2;
        const double W=Villa?2280.:1450.;
        const double H=Villa?790.:410.;
        const double LotY=Lot>=0 ? 1830.+2670.*Lot : -2020.+3100.*(Lot+1);
        const FVector Base(-11600.-Row*5600.,LotY,-2020);
        auto PlaceHome=[&](UInstancedStaticMeshComponent* Group,double X,double Y,double Z,FVector Size)
        { Detail(Group,Base+FVector(X,Y,Z),Size); };
        PlaceHome(Turf,0,0,2,{4000,2630,4});
        PlaceHome(Stone,-1340,0,5,{1360,232,6});
        Box(Base+FVector(0,0,H*.5),{1400,W,H},Lot%2?FLinearColor(.78f,.47f,.26f):FLinearColor(.44f,.64f,.7f));
        auto* Roof=Lot%2?Clay:Indigo;
        for(double S : {-1.,1.})
        {
            Roof->AddInstance(FTransform(FRotator(-S*25,0,0),Base+FVector(S*390,0,H+180),FVector(8.75,(W+160)*.01,.44)),true);
            for(int32 Floor=0;Floor<(Villa?2:1);++Floor)
            for(int32 Bay=1;Bay<=(Villa?3:2);++Bay)
            {
                const double Y=S*Bay*310;
                const double Z=190.+Floor*385;
                PlaceHome(Frame,-711,Y,Z,{22,200,210});
                PlaceHome((Bay+Lot)%3?Warm:Dark,-725,Y,Z,{9,176,180});
                PlaceHome(Frame,-733,Y,Z,{9,9,181});
                PlaceHome(Frame,-733,Y,Z,{9,176,8});
            }
            PlaceHome(Stone,-930,S*245,157,{40,40,314});
            PlaceHome(Turf,-1480,S*780,58,{165,650,116});
        }
        PlaceHome(Indigo,-715,0,124,{32,185,248});
        PlaceHome(Warm,-738,0,198,{16,118,50});
        PlaceHome(Roof,-855,0,322,{418,609,28});
        PlaceHome(Stone,390,381,H+325,{126,114,361});
        if (Villa)
        {
            PlaceHome(Stone,-861,0,397,{410,W,35});
            PlaceHome(Brass,-1050,0,525,{14,W,14});
            for(int32 K=-9;K<=9;++K) PlaceHome(Frame,-1050,K*120.,457,{8,8,126});
            Box(Base+FVector(0,970,510),{740,740,1020},Slate);
            PlaceHome(Indigo,0,970,1040,{819,819,42});
        }
    }
    for(int32 K=-9;K<=9;++K)
    {
        const double Y=K*1430.;
        Detail(Stone,{-28100,Y,-1900},{10,10,260});
        for(int32 Ring=0;Ring<5;++Ring)
            Detail(K%2?Clay:Ice,{-28100,Y,-1760.-Ring*11},{65.+Ring*60,65.+Ring*60,13},K*31.);
        for(double S : {-1.,1.})
            Detail(Stone,{-28400,Y+S*115,-2006},{215,81,40});
        if (K%2==0)
        {
            auto* Crate=Box({-29100,Y,-1955},{150,150,150},{.85f,.13f,.022f});
            Crate->Tags.Add(TEXT("HeatTarget"));
        }
    }
    // Three adjacent slabs preserve the original harbour channel and coastline.
    auto* GridRoad=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/AvenueRain.AvenueRain"));
    auto* Frontage=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Tenement.Tenement"));
    auto AddLand=[&](double Left,double Right,double South,double North)
    {
        auto* GroundTile=Box({(Left+Right)*.5,(South+North)*.5,-2060},{Right-Left,North-South,80},Slate);
        if (GridRoad) GroundTile->GetStaticMeshComponent()->SetMaterial(0,GridRoad);
    };
    AddLand(25000,ZoneSix::WestBank,-14000,14000);
    AddLand(ZoneSix::Left,-75000,-14000,14000);
    // Keep the original flat collision surface out of the park.
    AddLand(ZoneSix::Left,ZoneSix::WestBank,14000,GrandPark::South);
    AddLand(ZoneSix::Left,ZoneSix::WestBank,GrandPark::South+GrandPark::Span,ZoneSix::Limit);
    AddLand(ZoneSix::Left,GrandPark::Left,GrandPark::South,GrandPark::South+GrandPark::Span);
    AddLand(GrandPark::Left+GrandPark::Span,ZoneSix::WestBank,GrandPark::South,GrandPark::South+GrandPark::Span);
    AddLand(ZoneSix::Left,ZoneSix::WestBank,-ZoneSix::Limit,-14000);
    AddLand(ZoneSix::EastBank,ZoneSix::Right,-ZoneSix::Limit,ZoneSix::Limit);
    for (int32 Crossing : ZoneSix::Bridges)
    {
        const double Axis=MetroGrid::Cross(Crossing);
        auto* Deck=Box({150000,Axis,-2036},{50000,2300,32},Slate);
        if (GridRoad) Deck->GetStaticMeshComponent()->SetMaterial(0,GridRoad);
        for(double Side : {-1.,1.})
        {
            const double RailY=Axis+Side*1070;
            Box({150000,RailY,-1940},{50000,52,160},Slate);
            Detail(Warm,{150000,RailY,-1850},{50000,20,10});
            for(double Pier : {137500.,162500.})
            {
                Box({Pier,RailY,650},{450,385,7400},Slate);
                Bed.Pier(Pier,RailY,450,385);
                Detail(Warm,{Pier,RailY,4390},{467,408,80});
                for(int32 Wire=-8;Wire<=8;++Wire)
                {
                    const FVector Span(Wire*1330.,0,-5700.);
                    Steel->AddInstance(FTransform(Span.Rotation(),FVector(Pier,RailY,4010)+Span*.5,
                        FVector(Span.Size(),35,35)*.01),true);
                }
            }
        }
    }
    Bed.Build(Sky,SandScan);
    auto* CityBlocks=Batch(FLinearColor::White,Frontage);
    CityBlocks->SetCollisionProfileName(TEXT("BlockAll"));
    CityBlocks->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    CityBlocks->SetCanEverAffectNavigation(false);
    CityBlocks->SetCullDistances(105000,150000);
    auto* Crowns=Batch({.09f,.16f,.21f});
    Crowns->SetCullDistances(65000,105000);
    auto* Lawns=Batch(FLinearColor::White,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Meadow.Meadow")));
    auto* BarkLeaves=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Woodland.Woodland"));
    UInstancedStaticMeshComponent* ForestPools[4];
    for(int32 I=0;I<4;++I)
    {
        auto* Species=Batch(FLinearColor::White,BarkLeaves);
        Species->SetStaticMesh(ReadStreetMesh(FString::Printf(TEXT("Wood%d"),I),BarkLeaves));
        Species->SetCastShadow(true);
        Species->SetEvaluateWorldPositionOffset(true);
        Species->SetWorldPositionOffsetDisableDistance(24000);
        Species->SetCullDistances(54000,91000);
        ForestPools[I]=Species;
    }
    FRandomStream CanopyRng(889);
    auto Plant=[&](double X,double Y,double Z,bool Alpine)
    {
        const int32 Pick=CanopyRng.RandRange(0,99);
        const int32 Kind=Alpine?3:(Pick<41?0:Pick<77?1:Pick<86?2:3);
        const double Size=CanopyRng.FRandRange(.61f,1.57f);
        const double WidthScale=Size*CanopyRng.FRandRange(.73f,1.19f);
        ForestPools[Kind]->AddInstance(FTransform(FRotator(0,CanopyRng.FRandRange(0,360),0),
            FVector(X,Y,Z-2020.),FVector(WidthScale,WidthScale,Size)),true);
    };
    for(int32 I=0;I<4600;++I)
    {
        const double X=CanopyRng.FRandRange(-84000,119000), Y=CanopyRng.FRandRange(204500,230000);
        const double Z=ZoneSix::Ridge(X,Y);
        if (Z<12800) Plant(X,Y,Z,true);
    }
    for(int32 I=0;I<6800;++I)
    {
        const double X=CanopyRng.FRandRange(-55400,31400), Y=CanopyRng.FRandRange(34700,121300);
        if (FMath::Abs(X-GrandPark::AlongX(Y))<1030 || FMath::Abs(Y-GrandPark::AlongY(X))<1030) continue;
        const double Density=.5+.26*FMath::Sin(X*.00042)+.24*FMath::Sin(Y*.00031+X*.0002);
        if (CanopyRng.FRand()<Density) Plant(X,Y,GrandPark::Height(X,Y),Density>.84);
    }
    auto* LampPosts=Batch({.13f,.18f,.205f});
    auto* Globes=Batch({3.6f,1.55f,.48f},Lamp);
    LampPosts->SetCullDistances(20000,32000);
    Globes->SetCullDistances(20000,32000);
    FRandomStream BlocksRng(8023);
    for(int32 Column=-3;Column<24;++Column)
    for(int32 Row=-26;Row<26;++Row)
    {
        const double South=MetroGrid::Cross(Row), North=MetroGrid::Cross(Row+1);
        const double MidY=(South+North)*.5;
        const double Left=MetroGrid::Avenue(Column);
        if (Column<3 && (Row==-1 || Row==0)) continue;
        if ((Column>=8 && Column<=10) || ZoneSix::Mountains(Left+9000,MidY) ||
            ZoneSix::Runway(Left+9000,MidY) || (Column>=11 && Column<17 &&
            ((Row>=11 && Row<=20) || (Row>=-4 && Row<=4))) ||
            (Column==7 && Row>=-8 && Row<=0)) continue;
        if (GrandPark::Inside(Left+9000,MidY)) continue;
        for(double CornerX : {Left+801.,Left+17199.})
        for(double CornerY : {South+836.,North-836.})
        {
            Detail(LampPosts,{CornerX,CornerY,-1780},{16,16,480});
            Detail(Globes,{CornerX,CornerY,-1535},{64,52,24});
        }
        const bool Park=BlocksRng.FRand()<.045f;
        if (Park)
        {
            Detail(Lawns,{Left+9000,MidY,-2017},{15800,North-South-2200,6});
            for(int32 Tree=0;Tree<24;++Tree)
            {
                const FVector Foot(Left+BlocksRng.FRandRange(1550,16450),MidY+BlocksRng.FRandRange(-2600,2600),-2020);
                Plant(Foot.X,Foot.Y,6,false);
            }
            continue;
        }
        const bool Core=(Column>=-1 && Column<=6 && Row>=-18 && Row<=2);
        const bool Docks=Column>=20 || (Column==7 && Row<0);
        const int32 Bays=Docks?2:4;
        const double PitchCm=15600./Bays;
        for(int32 Bay=0;Bay<Bays;++Bay)
        for(double Side : {-1.,1.})
        {
            const double HalfBlock=(North-South)*.5-1250.;
            const double WidthCm=PitchCm-BlocksRng.FRandRange(110,410);
            const double DepthCm=HalfBlock-240.;
            const double Floors=Core?BlocksRng.RandRange(18,55):BlocksRng.RandRange(3,Docks?6:16);
            const double HeightCm=Floors*360.;
            const FVector Lot(Left+1200+(Bay+.5)*PitchCm,MidY+Side*(HalfBlock*.5+120),-2020);
            Detail(CityBlocks,Lot+FVector(0,0,HeightCm*.5),{WidthCm,DepthCm,HeightCm});
            Detail(Crowns,Lot+FVector(0,0,HeightCm+42),{WidthCm+38,DepthCm+38,84});
            Detail(Crowns,Lot+FVector(0,0,HeightCm+345),{WidthCm*.52,DepthCm*.46,615});
            if (Floors>43)
            {
                Detail(Steel,Lot+FVector(0,0,HeightCm+1410),{52,52,1560});
                Detail(Warm,Lot+FVector(0,0,HeightCm+2200),{80,80,80});
            }
        }
    }
    BuildLandmarks(Sky);
    BuildDistrict(Sky);

    Drone = Box(Target,{430,430,430},{1.f,.08f,.01f});
    ResetPilot();
}

void AHarborPilot::SetStreetLight(bool StormEnabled)
{
    bStorm=StormEnabled;
    if (!KeySun.IsValid() || !Haze.IsValid() || !StreetSky.IsValid() || !SkyBounce.IsValid()) return;
    bShowRain=false;
    if (SkyDome.IsValid())
    {
        auto* SkyPaint=LoadObject<UMaterialInterface>(nullptr,bStorm?
            TEXT("/Game/HarborGenerated/Eclipse.Eclipse"):TEXT("/Game/HarborGenerated/DaySky.DaySky"));
        SkyDome->SetVisibility(SkyPaint!=nullptr);
        if (SkyPaint) SkyDome->SetMaterial(0,SkyPaint);
    }
    // The cloud highlights, painted surfaces and actual shadows share sun 0.
    KeySun->SetWorldRotation(bStorm?FRotator(-7,155,0):FRotator(-47,-126,0));
    KeySun->SetIntensity(bStorm?4.8f:9.6f);
    KeySun->SetLightColor(bStorm?FLinearColor(.58f,1.f,.86f):FLinearColor(1.f,.81f,.55f));
    KeySun->SetLightSourceAngle(bStorm?.54f:1.65f);
    SkyBounce->SetWorldRotation(bStorm?FRotator(-25,-55,0):FRotator(-29,54,0));
    SkyBounce->SetLightColor(bStorm?FLinearColor(.49f,.68f,1.f):FLinearColor(.44f,.74f,1.f));
    SkyBounce->SetIntensity(bStorm?2.8f:2.1f);
    Haze->SetFogDensity(bStorm?.045f:.014f);
    Haze->SetFogHeightFalloff(bStorm?.2f:.115f);
    Haze->SetFogMaxOpacity(bStorm?1.f:.72f);
    Haze->SetFogInscatteringColor(bStorm?FLinearColor(.038f,.095f,.11f):FLinearColor(.41f,.76f,.8f));
    Haze->SetStartDistance(bStorm?4000.f:2600.f);
    // Beyond the play area the painted horizon already contains its haze.
    Haze->SetFogCutoffDistance(bStorm?0.f:320000.f);
    StreetSky->SetLightColor(bStorm?FLinearColor::White:FLinearColor(.81f,.87f,1.f));
    StreetSky->SetLowerHemisphereColor(bStorm?FLinearColor::Black:FLinearColor(.09f,.12f,.18f));
    StreetSky->SetIntensity(bStorm?1.6f:.86f);
    StreetSky->RecaptureSky();
}

void AHarborPilot::ResetPilot()
{
    auto* Move = GetCharacterMovement();
    Move->StopMovementImmediately();
    Move->SetMovementMode(MOVE_Falling);
    SetActorLocation(Stage==2 ? Beacon : Launch,false,nullptr,ETeleportType::TeleportPhysics);
    if (Stage==2) Move->SetMovementMode(MOVE_Flying);
    if (Controller) Controller->SetControlRotation(Stage==2 ? FRotator::ZeroRotator : StreetView);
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
    if (auto* Boom=FindComponentByClass<USpringArmComponent>())
    {
        const bool Inspect=Down(EKeys::C);
        Boom->bUsePawnControlRotation=!Inspect;
        Boom->TargetArmLength=Inspect ? 201.f : 320.f;
        Boom->SocketOffset=Inspect ? FVector(0,0,12) : FVector(0,52,59);
        if (Inspect) Boom->SetRelativeRotation(FRotator(0,180,0));
        else if (!Boom->GetRelativeRotation().IsNearlyZero()) Boom->SetRelativeRotation(FRotator::ZeroRotator);
    }
    if (bStorm)
    {
        const float SkyTime=GetWorld()->GetTimeSeconds();
        const float Front=.5f+.5f*FMath::Sin(SkyTime*.035f+.2f);
        bShowRain=Front>.54f;
        if (Haze.IsValid()) Haze->SetFogDensity(.017f+.025f*Front);
        if (KeySun.IsValid()) KeySun->SetIntensity(4.8f+Front*11.f*FMath::Pow(FMath::Max(0.f,FMath::Cos(SkyTime*.87f)),45.f));
    }
    if (RideInput(PC,Dt)) return;
    const bool Toggle = bToggleRequested;
    const bool JumpNow = bJumpRequested;
    const bool ResetNow = bRetryRequested;
    bToggleRequested=bJumpRequested=bRetryRequested=false;
    if (ResetNow || GetActorLocation().Z < SeaLevel)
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
    bHeating=Down(EKeys::E)||Down(EKeys::LeftMouseButton)||Down(EKeys::Gamepad_RightTrigger);
    PoseSuit(Dt);

    const FVector Here = GetActorLocation();
    if (Stage==0 && FVector::Dist(Here,Beacon)<GateRadius) Stage=1;
    bContact=false;
    if (bHeating)
    {
        FVector Eye;
        FRotator View;
        PC->GetPlayerViewPoint(Eye,View);
        BeamEnd=Eye+View.Vector()*30000.;
        FHitResult Hit;
        FCollisionQueryParams Params;
        Params.AddIgnoredActor(this);
        bContact=GetWorld()->LineTraceSingleByChannel(Hit,Eye,BeamEnd,ECC_Visibility,Params);
        if (bContact) BeamEnd=Hit.ImpactPoint;
        if (StreetRay(Eye,View.Vector(),Dt))
        {
            bContact=true;
            HeatTime=0;
        }
        else if (bContact)
        {
            SurfaceNormal=Hit.ImpactNormal;
            auto* Victim=Hit.GetActor();
            const bool Mission=Stage==1 && Drone.IsValid() && Victim==Drone.Get();
            if (Victim && (Mission || Victim->ActorHasTag(TEXT("HeatTarget"))))
            {
                if (HeatingTarget.Get()!=Victim) HeatTime=0;
                HeatingTarget=Victim;
                HeatTime+=Dt;
                if (HeatTime>.34f)
                {
                    StartBurst(Victim->GetActorLocation());
                    Victim->Destroy();
                    if (Mission) Stage=2;
                    HeatTime=0;
                }
            }
            else HeatTime=0;
        }
    }
    if (!bContact) HeatTime=0;
    AnimateDistrict(Dt);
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
    const bool InVehicle=Pilot->Crowd.IsValidIndex(Pilot->Riding);
    const FVector Here=InVehicle ? Pilot->Crowd[Pilot->Riding].Ground : Pilot->GetActorLocation();
    const double East=Here.X, Northing=Here.Y;
    const bool OnMap=ZoneMap::Covered(East,Northing);
    const TCHAR* DistrictName=!OnMap?TEXT("Outside Zone 6"):
        ZoneSix::Mountains(East,Northing)?TEXT("Summit Ridge"):
        FMath::Square((East-151000.)/8600.)+FMath::Square((Northing+202000.)/6850.)<=1.?TEXT("Liberty Island"):
        East>=ZoneSix::WestBank && East<=ZoneSix::EastBank?
            (ZoneSix::Bridge(Northing)?TEXT("River Bridge"):TEXT("Grand River")):
        East>409000?TEXT("The Shield"):
        ZoneSix::Runway(East,Northing)?TEXT("Arachnia Airport"):
        East>ZoneSix::EastBank?(Northing>100000?TEXT("Spaceport"):
            Northing<-30000?TEXT("Transit District"):TEXT("Citadel Plaza")):
        GrandPark::Inside(East,Northing)?TEXT("Grand Park"):
        Northing>123000?TEXT("North Heights"):East>105000?TEXT("East Docks"):
        East<-26400 && FMath::Abs(Northing)<14000?TEXT("West Beach"):TEXT("Midtown");
    if (PC->IsInputKeyDown(EKeys::M))
    {
        // Use the vehicle's forward axis when the pilot is hidden in a ride.
        const double Bearing=InVehicle ? Pilot->Crowd[Pilot->Riding].Yaw+90. : Pilot->GetActorRotation().Yaw;
        const FVector Dir=FRotator(0,Bearing,0).Vector();
        const FLinearColor Ink(.003f,.009f,.02f);
        auto DrawLocator=[&](float Px,float Py,float Dx,float Dy)
        {
            const float Magnitude=FMath::Max(.00001f,FMath::Sqrt(Dx*Dx+Dy*Dy));
            Dx/=Magnitude;
            Dy/=Magnitude;
            const float SizePx=FMath::Clamp(Y/450.f,.8f,1.65f);
            auto Arrow=[&](FLinearColor Tint,float Stroke)
            {
                for(float Side : {-1.f,1.f})
                    DrawLine(Px+Dx*19*SizePx,Py+Dy*19*SizePx,
                             Px+(Dx*10-Side*Dy*6)*SizePx,Py+(Dy*10+Side*Dx*6)*SizePx,Tint,Stroke*SizePx);
            };
            Arrow(Ink,6);
            Arrow(Aqua,3);
            auto Disc=[&](float Radius,FLinearColor Tint)
            {
                const float R=Radius*SizePx;
                for(int32 Row=-int32(R);Row<=int32(R);++Row)
                {
                    const float Half=FMath::Sqrt(FMath::Max(0.f,R*R-float(Row*Row)));
                    DrawRect(Tint,Px-Half,Py+Row,2*Half+1,1);
                }
            };
            Disc(9,Ink);
            Disc(7,FLinearColor::White);
            Disc(5,FLinearColor(.005f,.44f,.93f));
        };
        auto DrawReadout=[&](float LeftPx,float TopPx,bool Artwork)
        {
            DrawRect(Ink,LeftPx,TopPx,216,110);
            DrawRect(Aqua,LeftPx,TopPx,3,110);
            DrawText(OnMap?TEXT("YOUR LOCATION"):TEXT("OUTSIDE MAP"),Aqua,LeftPx+14,TopPx+10);
            DrawText(DistrictName,FLinearColor::White,LeftPx+14,TopPx+30,nullptr,1.16f);
            DrawText(FString::Printf(TEXT("X  %.1f m     Y  %.1f m"),East/100.,Northing/100.),
                     FLinearColor::White,LeftPx+14,TopPx+56);
            DrawText(Artwork?TEXT("N    Exact grid"):SatelliteMap?TEXT("N    Satellite view"):TEXT("Zone 06    /    Live grid"),
                     Aqua,LeftPx+14,TopPx+82);
        };
        if (!bCheckedMapFile)
        {
            bCheckedMapFile=true;
            TArray<uint8> FileBytes;
            const FString ArtPath=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Maps/Zone6.original"));
            if (FFileHelper::LoadFileToArray(FileBytes,*ArtPath) && !FileBytes.IsEmpty())
                SatelliteMap=FImageUtils::ImportBufferAsTexture2D(FileBytes);
        }
        if (SatelliteMap && PC->WasInputKeyJustPressed(EKeys::N)) bShowLiveMap=!bShowLiveMap;
        if (SatelliteMap && !bShowLiveMap)
        {
            const auto MapFrame=ZoneMap::Fit(X*2,Y*2,SatelliteMap->GetSizeX(),SatelliteMap->GetSizeY());
            DrawRect(FLinearColor::Black,0,0,X*2,Y*2);
            DrawTexture(SatelliteMap.Get(),float(MapFrame.left),float(MapFrame.top),
                        float(MapFrame.width),float(MapFrame.height),0.f,0.f,1.f,1.f,
                        FLinearColor::White,BLEND_Opaque);
            if (OnMap)
            {
                const auto Pin=MapFrame.Screen(East,Northing);
                // Project both sides of the heading to follow slanted streets and bridges.
                const auto Tip=MapFrame.Screen(East+Dir.X*150.,Northing+Dir.Y*150.);
                const auto Tail=MapFrame.Screen(East-Dir.X*150.,Northing-Dir.Y*150.);
                DrawLocator(float(Pin.x),float(Pin.y),float(Tip.x-Tail.x),float(Tip.y-Tail.y));
            }
            if (MapFrame.left>=244.) DrawReadout(20,Y-55,true);
            else if (!OnMap) DrawReadout(X-108,Y-55,true);
            return;
        }
        const float Extent=FMath::Min(X,Y)*1.74f;
        const float ScaleMap=Extent/500000.f;
        auto MX=[&](double U){return X+float(U-165000.)*ScaleMap;};
        auto MY=[&](double V){return Y-float(V)*ScaleMap;};
        DrawRect(FLinearColor(0,.009f,.022f,.95f),0,0,X*2,Y*2);
        const FLinearColor Ocean(.012f,.105f,.17f), Land(.047f,.073f,.11f), Grid(.1f,.16f,.21f);
        DrawRect(Land,MX(-85000),MY(250000),Extent,Extent);
        for(int32 I=-3;I<=24;++I)
        {
            const float A=MX(MetroGrid::Avenue(I));
            DrawLine(A,MY(-240000),A,MY(240000),Grid);
        }
        for(int32 I=-26;I<=26;++I)
        {
            const float B=MY(MetroGrid::Cross(I));
            DrawLine(MX(-75000),B,MX(411000),B,Grid);
        }
        DrawRect(Ocean,MX(125000),MY(250000),50000*ScaleMap,Extent);
        DrawRect(Ocean,MX(-75000),MY(14000),48600*ScaleMap,28000*ScaleMap);
        DrawRect(FLinearColor(.03f,.17f,.12f),MX(-57000),MY(123000),90000*ScaleMap,90000*ScaleMap);
        DrawRect(Land,MX(214000),MY(-97000),106000*ScaleMap,106000*ScaleMap);
        for(int32 I:ZoneSix::Bridges)
        {
            const float B=MY(MetroGrid::Cross(I));
            DrawLine(MX(125000),B,MX(175000),B,Aqua,3);
        }
        DrawRect(Land,MX(142400),MY(-195150),17200*ScaleMap,13700*ScaleMap);
        auto Label=[&](const TCHAR* Name,double U,double V)
        { DrawText(Name,FLinearColor::White,MX(U),MY(V),nullptr,FMath::Clamp(Extent/820.f,.72f,1.3f)); };
        Label(TEXT("ZONE 06   /   SPIDER ISLAND"),-85000,274000);
        Label(TEXT("Summit Ridge"),-44000,231000);
        Label(TEXT("North Heights"),-10000,171000);
        for(int32 I=0;I<64;++I)
        {
            const double A=GrandPark::Span*I/64., B=GrandPark::Span*(I+1)/64.;
            const double Ax=GrandPark::Left+A, Bx=GrandPark::Left+B;
            const double Ay=GrandPark::South+A, By=GrandPark::South+B;
            DrawLine(MX(Ax),MY(GrandPark::AlongY(Ax)),MX(Bx),MY(GrandPark::AlongY(Bx)),Aqua,1.5f);
            DrawLine(MX(GrandPark::AlongX(Ay)),MY(Ay),MX(GrandPark::AlongX(By)),MY(By),Aqua,1.5f);
        }
        Label(TEXT("Grand Park"),-52000,111000);
        Label(TEXT("Midtown"),-15000,-32000);
        Label(TEXT("East Docks"),63000,-61000);
        Label(TEXT("Liberty Island"),126000,-202000);
        Label(TEXT("Spaceport"),214000,154000);
        Label(TEXT("Citadel Plaza"),221000,25000);
        Label(TEXT("Transit"),212000,-35000);
        Label(TEXT("Arachnia Airport"),221000,-145000);
        if (OnMap) DrawLocator(MX(East),MY(Northing),float(Dir.X),float(-Dir.Y));
        if (X-Extent*.5f>=244.f) DrawReadout(20,Y-55,false);
        else DrawText(FString::Printf(TEXT("%s    X %.1f m   Y %.1f m"),DistrictName,East/100.,Northing/100.),
                      Aqua,MX(-85000),MY(-259000));
        return;
    }
    const TCHAR* Goals[] = {TEXT("Fly through the cyan ring"),TEXT("Hold fire on the orange cube"),
        TEXT("Switch off flight above the mint pad"),TEXT("Landing confirmed  /  Course complete")};
    DrawRect(FLinearColor(0,.015f,.04f,.84f),22,24,420,73);
    const bool Exploring=Pilot->Stage==0 && !Pilot->GetCharacterMovement()->IsFlying();
    DrawText(Exploring?TEXT("SPIDER ISLAND    /    FREE ROAM"):TEXT("SPIDER ISLAND    /    01    HARBOUR RUN"),Aqua,36,36);
    DrawText(Exploring?DistrictName:Goals[Pilot->Stage],FLinearColor::White,36,60,nullptr,1.2f);
    DrawText(TEXT("Hold M   Map     N   Switch map     C   Suit"),Aqua,36,104);
    DrawText(TEXT("Hold LMB / E   Heat beam"),Aqua,36,124);
    DrawLine(X-7,Y,X+7,Y,Aqua,2);
    DrawLine(X,Y-7,X,Y+7,Aqua,2);
    if (!Exploring && Pilot->Stage<3)
    {
        FVector2D Screen;
        const FVector Goal = Pilot->Objective();
        const int32 Meters = FMath::RoundToInt(FVector::Dist(Pilot->GetActorLocation(),Goal)/100.);
        if (PC->ProjectWorldLocationToScreen(Goal,Screen,true))
            DrawText(FString::Printf(TEXT("< %d m >"),Meters),FLinearColor::White,
                FMath::Clamp(float(Screen.X)-30,10.f,X*2-95),FMath::Clamp(float(Screen.Y)-44,100.f,Y*2-70));
        else DrawText(TEXT("Turn around"),Aqua,X-45,Y+36);
    }
    if (East>25000 || FMath::Abs(Northing)>14000.)
    {
        const int32 AvenueNo=FMath::RoundToInt((East-MetroGrid::West)/MetroGrid::Block)+4;
        const int32 CrossNo=FMath::Max(0,FMath::RoundToInt((FMath::Abs(Northing)-6000.)/9000.));
        DrawText(FString::Printf(TEXT("AVE %02d    /    %s %02d ST    /    %s"),AvenueNo,
            Northing<0?TEXT("S"):TEXT("N"),CrossNo,DistrictName),Aqua,36,175);
    }
    if (!Pilot->StreetPrompt.IsEmpty())
    {
        DrawRect(FLinearColor(.01f,.02f,.04f,.9f),X-265,Y*2-122,530,40);
        DrawText(Pilot->StreetPrompt,Aqua,X-250,Y*2-112,nullptr,1.2f);
    }
    DrawText(FString::Printf(TEXT("$%d"),Pilot->Wallet),Aqua,36,148);
    if (Pilot->Riding!=INDEX_NONE) return;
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
    if (!InWorld.IsGameWorld() || InWorld.GetNetMode()!=NM_Standalone) return;
    const bool bEntryLevel=InWorld.GetMapName().EndsWith(TEXT("Entry"));
    if (!bEntryLevel && !InWorld.GetAuthGameMode<AHarborMode>()) return;

    // One blendable per world, independent of pawn respawns and camera changes.
    if (auto* Volume=InWorld.SpawnActor<APostProcessVolume>())
    {
        Volume->bUnbound=true;
        Volume->bEnabled=true;
        Volume->BlendWeight=1.f;
        if (!StormRequested()) GradeDaylight(Volume->Settings);
        if (auto* InkMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/HarborInk.HarborInk")))
        {
            auto* Ink=UMaterialInstanceDynamic::Create(InkMaterial,Volume);
            Ink->SetScalarParameterValue(TEXT("Waterline"),static_cast<float>(SeaLevel));
            Volume->Settings.WeightedBlendables.Array.Emplace(1.f,Ink);
        }
        else
            UE_LOG(LogTemp, Warning, TEXT("HarborInk missing. Run Tools/Materials.py to enable outlines."));
    }

    if (!bEntryLevel) return;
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
            PC->SetControlRotation(StreetView);
            PC->ClientSetHUD(AHarborHUD::StaticClass());
            if (Original) Original->Destroy();
        }
    }));
}
