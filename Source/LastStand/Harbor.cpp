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
#include "Components/PointLightComponent.h"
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
    // GTA 5 (Los Santos) photorealistic ACES filmic daylight grading, volumetric depth, SSR & grounded AO.
    Grade.bOverride_AutoExposureMethod=true;
    Grade.AutoExposureMethod=AEM_Manual;
    Grade.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    Grade.AutoExposureApplyPhysicalCameraExposure=false;
    Grade.bOverride_AutoExposureBias=true;
    Grade.AutoExposureBias=0.12f;
    Grade.bOverride_FilmSlope=true;
    Grade.FilmSlope=.94f;
    Grade.bOverride_FilmToe=true;
    Grade.FilmToe=.56f;
    Grade.bOverride_FilmShoulder=true;
    Grade.FilmShoulder=.24f;
    Grade.bOverride_BloomIntensity=true;
    Grade.BloomIntensity=.48f;
    Grade.bOverride_BloomThreshold=true;
    Grade.BloomThreshold=1.12f;
    Grade.bOverride_VignetteIntensity=true;
    Grade.VignetteIntensity=.24f;
    Grade.bOverride_AmbientOcclusionIntensity=true;
    Grade.AmbientOcclusionIntensity=.72f;
    Grade.bOverride_AmbientOcclusionRadius=true;
    Grade.AmbientOcclusionRadius=260.f;
    Grade.bOverride_ScreenSpaceReflectionIntensity=true;
    Grade.ScreenSpaceReflectionIntensity=100.f;
    Grade.bOverride_ScreenSpaceReflectionQuality=true;
    Grade.ScreenSpaceReflectionQuality=90.f;
    Grade.bOverride_ColorOffsetShadows=true;
    Grade.ColorOffsetShadows=FVector4(.004,.007,.012,0.);
    Grade.bOverride_ColorContrast=true;
    Grade.ColorContrast=FVector4(1.06,1.05,1.04,1.);
    Grade.bOverride_ColorSaturation=true;
    Grade.ColorSaturation=FVector4(1.08,1.07,1.05,1.);
    Grade.bOverride_ColorSaturationHighlights=true;
    Grade.ColorSaturationHighlights=FVector4(1.04,1.02,1.,1.06);
    Grade.bOverride_ColorGainHighlights=true;
    Grade.ColorGainHighlights=FVector4(1.06,1.02,.96,1.);
    Grade.bOverride_MotionBlurAmount=true;
    Grade.MotionBlurAmount=.14f;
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
    auto* JetLight=SkyPart<UPointLightComponent>(Sky);
    JetLight->SetCastShadows(false);
    JetLight->SetIntensity(0.f);
    JetLight->SetAttenuationRadius(750.f);
    JetLight->SetLightColor(FLinearColor(0.32f,0.72f,1.0f));
    SuitGlow=JetLight;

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
    auto* Brass = Batch({1.f,.43f,.09f}); Brass->SetCullDistances(38000,62000);
    auto* Steel = Batch({.38f,.46f,.52f}); Steel->SetCullDistances(45000,72000);
    auto* Ice = Batch({.08f,.82f,1.f}); Ice->SetCullDistances(45000,72000);
    auto* Light = Batch({1.f,.86f,.61f}); Light->SetCullDistances(45000,72000);
    auto* Dark = Batch({.024f,.061f,.088f},Glass); Dark->SetCullDistances(38000,62000);
    auto* Frame = Batch({.044f,.055f,.061f}); Frame->SetCullDistances(32000,52000);
    auto* Stone = Batch({.33f,.27f,.22f}); Stone->SetCullDistances(38000,62000);
    auto* RoofParapet = Batch({.86f,.87f,.89f});
    RoofParapet->SetCollisionProfileName(TEXT("BlockAll"));
    RoofParapet->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    RoofParapet->SetCullDistances(65000,105000);
    auto* RoofPaver = Batch({.73f,.71f,.67f});
    RoofPaver->SetCollisionProfileName(TEXT("BlockAll"));
    RoofPaver->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    RoofPaver->SetCullDistances(58000,92000);
    auto* RoofTimber = Batch({.44f,.27f,.14f});
    RoofTimber->SetCullDistances(45000,72000);
    auto* RoofGrass = Batch({.14f,.44f,.16f});
    RoofGrass->SetCullDistances(45000,72000);
    auto* Warm = Batch({1.6f,.84f,.38f},Lamp); Warm->SetCullDistances(55000,88000);
    auto* Cool = Batch({.36f,.65f,.8f},Lamp); Cool->SetCullDistances(55000,88000);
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
            // Vary the street wall, glazing pattern, colour, size and roof line independently.
            const int32 Style=Rng.RandRange(0,5);
            const double H = 365.*(Style==0 ? Rng.RandRange(3,10) : Style==4 ? Rng.RandRange(14,30) : Rng.RandRange(5,22));

            const bool Avenue = I==-2 || I==-1 || I==1 || I==2 || I==7 || I==8;
            const double Setback=(I==-2 || I==1 || I==7)?-600.:600.;
            const FVector Base(I*2000.+(Avenue?Setback:0.),K*2100.,-2020);
            const double Width = Avenue ? Rng.FRandRange(940.f,1180.f) : Rng.FRandRange(880.f,1460.f);
            const double Depth = Rng.FRandRange(980.f,1720.f);
            const FVector Top = Base+FVector(0,0,H);
            const FLinearColor Cladding[]={
                {.055f,.47f,.51f},{.81f,.22f,.105f},{.095f,.21f,.56f},{.77f,.63f,.43f},
                {.14f,.17f,.22f},{.74f,.51f,.18f},{.46f,.12f,.17f},{.14f,.42f,.29f}
            };
            const FLinearColor PickColor = Cladding[Rng.RandRange(0,7)];
            auto* FacadeBlock=Box(Base+FVector(0,0,H/2),{Width,Depth,H},PickColor);
            // Zero raw brick textures on skyscrapers — sleek reflective curtain-wall glass & architectural metal/concrete!
            if (CurtainGlass && (Style==2 || Style==4 || Style==1)) FacadeBlock->GetStaticMeshComponent()->SetMaterial(0,CurtainGlass);
            else if (auto* MW=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/MetroWall.MetroWall")))
                FacadeBlock->GetStaticMeshComponent()->SetMaterial(0,MW);
            else if (CurtainGlass) FacadeBlock->GetStaticMeshComponent()->SetMaterial(0,CurtainGlass);
            // Flush zero-overhang perimeter parapet walls + recessed modern roof deck (no overhanging slab!)
            const double HParT=32., HParH=86.;
            for (double PS : {-1.,1.})
            {
                Detail(RoofParapet,Top+FVector(PS*(Width*.5-HParT*.5),0,HParH*.5),{HParT,Depth,HParH});
                Detail(RoofParapet,Top+FVector(0,PS*(Depth*.5-HParT*.5),HParH*.5),{Width-HParT*2.,HParT,HParH});
                Detail(Frame,Top+FVector(PS*(Width*.5-HParT*.5),0,HParH+6.),{HParT+8.,Depth+4.,10.});
                Detail(Frame,Top+FVector(0,PS*(Depth*.5-HParT*.5),HParH+6.),{Width+4.,HParT+8.,10.});
            }
            Detail(RoofPaver,Top+FVector(0,0,8.),{Width-HParT*2.,Depth-HParT*2.,18.});
            Detail(Dark,Base+FVector(0,0,210),{Width+30,Depth+30,345});
            Detail(Steel,Base+FVector(0,0,411),{Width+105,Depth+105,39});
            if (Style==2 || Style==4)
            {
                // Sleek recessed mechanical penthouse + skylight louver grid + rooftop beacon
                Detail(RoofParapet,Top+FVector(0,0,150.),{Width*.48,Depth*.44,280.});
                Detail(Frame,Top+FVector(0,0,296.),{Width*.44,Depth*.40,12.});
                for (int32 G=-2; G<=2; ++G)
                    Detail(Steel,Top+FVector(G*(Width*.14),0,24.),{10.,Depth*.82,10.});
                Detail(Steel,Top+FVector(Width*.12,0,660.),{22,22,740});
                Detail(Warm,Top+FVector(Width*.12,0,1035.),{40,40,42});
            }
            else if (Style==5)
            {
                // Landscaped rooftop lounge deck with timber terrace & pergola pavilion
                Detail(RoofTimber,Top+FVector(-Width*.16,0,22.),{Width*.44,Depth*.62,14.});
                Detail(RoofGrass,Top+FVector(Width*.24,0,22.),{Width*.28,Depth*.72,14.});
                Detail(RoofParapet,Top+FVector(-Width*.16,Depth*.22,120.),{Width*.42,Depth*.28,190.});
                Detail(Dark,Top+FVector(-Width*.16,Depth*.08,118.),{Width*.34,12.,165.});
                for (double PX : {-1.,1.}) for (double PY : {-1.,1.})
                    Detail(Frame,Top+FVector(-Width*.16+PX*(Width*.16),-Depth*.12+PY*(Depth*.16),118.),{14.,14.,185.});
                Detail(Dark,Top+FVector(-Width*.16,-Depth*.12,214.),{Width*.36,Depth*.36,10.});
                Detail(Warm,Top+FVector(-Width*.16,-Depth*.12,202.),{Width*.24,18.,8.});
            }
            else
            {
                // Clean recessed parapet skylight-grid / mechanical roof (ref style)
                const int32 Nx=5, Ny=5;
                for (int32 gx=0; gx<=Nx; ++gx)
                {
                    const double lx=-Width*.38+gx*(Width*.76/Nx);
                    Detail(Steel,Top+FVector(lx,0,22.),{8.,Depth*.78,8.});
                }
                for (int32 gy=0; gy<=Ny; ++gy)
                {
                    const double ly=-Depth*.38+gy*(Depth*.76/Ny);
                    Detail(Steel,Top+FVector(0,ly,22.),{Width*.78,8.,8.});
                }
                Detail(RoofParapet,Top+FVector(Width*.20,Depth*.20,76.),{Width*.26,Depth*.24,120.});
                Detail(Steel,Top+FVector(-Width*.22,-Depth*.18,52.),{130.,110.,68.});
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
    // Three parallel bridges across the Harbour Channel so Market District connects cleanly to East Bank.
    for (double BridgeY : {-9000., 0., 9000.})
    {
        Box({7000,BridgeY,-2036},{4000,960,32},Slate);
        for (int32 K=-6;K<=6;++K)
            Detail(Stone,{7000.+K*300,BridgeY,-2019},{164,10,2});
        for (int32 S : {-1,1})
        {
            Box({7000,BridgeY+460.*S,-1965},{4000,24,110},Slate);
            Detail(Brass,{7000,BridgeY+460.*S,-1906},{4000,29,9});
            for (double X : {5600.,8400.})
            {
                Box({X,BridgeY+460.*S,-1545},{145,145,3020},Slate);
                Bed.Pier(X,BridgeY+460.*S,145,145);
            }
            if (BridgeY==0.)
            {
                for (int32 K=-14; K<=14; ++K)
                {
                    const double Height=845.+K*K*5.;
                    Detail(Steel,{7000.+K*100,460.*S,-1900+Height/2},{10,12,Height});
                    Detail(Light,{7000.+K*100,460.*S,-1900+Height},{105,18,24});
                }
            }
            else
            {
                for (int32 K=-4; K<=4; ++K)
                {
                    Detail(Steel,{7000.+K*400,BridgeY+460.*S,-1760},{14,14,320});
                    Detail(Warm,{7000.+K*400,BridgeY+460.*S,-1590},{34,26,22});
                }
            }
        }
    }
    // === REBUILT CONTINUOUS WEST COAST BEACH (one sweeping seamless coastline facing the ocean!) ===
    // Runs continuously along the entire West ocean edge of the city (Y = -248000..+204000, meeting Summit Ridge!).
    constexpr double CoastSouth=-248000., CoastNorth=204000.;
    constexpr double CoastMidY=(CoastSouth+CoastNorth)*0.5;
    constexpr double CoastLenY=CoastNorth-CoastSouth;
    // Residential ground pad tucked strictly east of the coastal promenade (-26400..-9000)
    Box({-17700,0,-2090},{17400,28000,140},Slate);
    // 1. Solid architectural coastal seawall, boardwalk promenade, retaining boundary & beach-access steps (X = -26400..-27900)
    Box({-27150,CoastMidY,-2030},{1500,CoastLenY,60},FLinearColor(.78f,.76f,.72f));
    // Solid city-to-promenade stone curb & continuous concrete retaining seawall along ocean edge (with stair openings!)
    for (double SegY=CoastSouth; SegY<CoastNorth; SegY+=18000.)
    {
        const double SegEnd=FMath::Min(CoastNorth,SegY+18000.);
        const double OpenMid=SegY+9000.;
        const bool InPark=GrandPark::Inside(-27900.,OpenMid);
        // Two solid wall segments leaving a 1200cm beach-access stairway opening every 180m
        for (int32 Half=0; Half<2; ++Half)
        {
            const double A=(Half==0)?SegY:(OpenMid+600.);
            const double B=(Half==0)?(OpenMid-600.):SegEnd;
            const double L=B-A;
            if (L<200.) continue;
            const double M=(A+B)*0.5;
            if (!GrandPark::Inside(-27900.,M))
            {
                // Solid BlockAll white coastal seawall parapet separating promenade from beach sand
                Box({-27900.,M,-1955.},{92.,L,115.},FLinearColor(.86f,.85f,.81f));
                Detail(Stone,{-27900.,M,-1892.},{118.,L,18.});
                Detail(Steel,{-27900.,M,-1845.},{16.,L,12.});
                // Low stone border curb on city side of boardwalk
                Box({-26420.,M,-1996.},{80.,L,48.},FLinearColor(.76f,.75f,.72f));
            }
        }
        if (!InPark && OpenMid>-180000. && OpenMid<180000.)
        {
            // Wide solid walkable beach-access stairway descending from boardwalk down onto golden sand
            for (int32 St=0; St<4; ++St)
                Box({-28050.-St*75.,OpenMid,-2000.-St*16.},{88.,1200.,32.},FLinearColor(.82f,.80f,.76f));
            // Stone entry bollards with warm coastal LED caps framing each staircase
            for (double BS : {-1.,1.})
            {
                Box({-27900.,OpenMid+BS*640.,-1935.},{110.,110.,155.},FLinearColor(.86f,.85f,.81f));
                Detail(Warm,{-27900.,OpenMid+BS*640.,-1850.},{48.,48.,18.});
            }
        }
    }
    // Promenade railing posts, warm boulevard lamps & coastal green planter beds
    for (double PY=-180000.; PY<=180000.; PY+=3600.)
    {
        if (GrandPark::Inside(-27900.,PY)) continue;
        Detail(Steel,{-27900.,PY,-1865.},{18.,18.,44.});
        if (FMath::Fmod(FMath::Abs(PY),7200.)<10.)
        {
            Detail(Steel,{-27600.,PY,-1720.},{20.,20.,560.});
            Detail(Warm,{-27820.,PY,-1440.},{60.,30.,16.});
            // Stone planter bed separating city edge & promenade
            Detail(Stone,{-26750.,PY+1800.,-1988.},{220.,680.,36.});
            Detail(RoofGrass,{-26750.,PY+1800.,-1968.},{190.,640.,14.});
        }
    }
    // Low coastal marker buoys & end rock jetties framing the shoreline and beach boundaries cleanly
    for (double BuoyY=-160000.; BuoyY<=160000.; BuoyY+=4800.)
        Detail(Brass,{-54800.,BuoyY,-2092.},{58.,58.,46.});
    // 2. Wide seamless golden dry sand beach sloping gently westward (X = -27900..-46000) — zero gap stripes!
    auto* DryBeach=Box({-36950,CoastMidY,-2092},{18300,CoastLenY,110},{.88f,.72f,.48f});
    // 3. Smooth darker wet tidal sand slipping seamlessly beneath the turquoise ocean surface (X = -45600..-55200)
    auto* WetBeach=Box({-50400,CoastMidY,-2124},{9600,CoastLenY,110},{.68f,.52f,.33f});
    WetBeach->SetActorRotation(FRotator(0.,0.,0.));
    // Continuous underwater sandy drop-off shelf running the ENTIRE length of the West Coast for surf foam!
    Bed.Shelf({-54200,CoastSouth},{-54200,CoastNorth},{-66500,CoastNorth},{-66500,CoastSouth},880.);
    if (SandScan)
    {
        DryBeach->GetStaticMeshComponent()->SetMaterial(0,SandScan);
        WetBeach->GetStaticMeshComponent()->SetMaterial(0,SandScan);
    }
    // 4. Clean wooden ocean pier extending straight West into deep turquoise water at Y = 0
    Box({-55500,0,-1955},{16000,980,36},FLinearColor(.36f,.24f,.14f));
    Detail(RoofTimber,{-55500,0,-1935},{16000,940,10});
    for (double S : {-1.,1.})
    {
        Detail(RoofTimber,{-55500,S*470.,-1848},{16000,18,14});
        for (int32 K=0; K<=12; ++K)
        {
            const double PX=-48500.-K*1250.;
            Box({PX,S*470.,-2040},{36,36,440},Slate);
            Detail(Steel,{PX,S*470.,-1895},{18,18,105});
            Detail(Warm,{PX,S*470.,-1832},{26,26,20});
        }
    }
    // Pier end overlook deck pavilion
    Box({-63800,0,-1955},{1800,1900,36},FLinearColor(.36f,.24f,.14f));
    auto* Clay=Batch({.36f,.07f,.044f});
    auto* Indigo=Batch({.04f,.08f,.16f});
    auto* Turf=Batch({.036f,.19f,.11f});
    // 5. Distributed beach life along the entire city waterfront (umbrellas, loungers, lifeguard towers & boulders!)
    FRandomStream CoastRng(512);
    for (double BY=-110000.; BY<=110000.; BY+=5200.)
    {
        // Avoid overlapping right onto the central pier deck
        if (FMath::Abs(BY)<1800.) continue;
        for (int32 U=0; U<2; ++U)
        {
            const double UX=CoastRng.FRandRange(-43500.f,-31500.f);
            const double UY=BY+CoastRng.FRandRange(-1600.f,1600.f);
            if (GrandPark::Inside(UX,UY)) continue;
            Detail(Steel,{UX,UY,-1915},{12,12,240});
            auto* Canopy=((int32(FMath::Abs(BY)/5200)+U)%4==0)?Clay:(((int32(FMath::Abs(BY)/5200)+U)%4==1)?Ice:(((int32(FMath::Abs(BY)/5200)+U)%4==2)?Brass:Light));
            Detail(Canopy,{UX,UY,-1790},{360,360,26},U*33.);
            Detail(Light,{UX+125.,UY+95.,-2024},{185,72,26},U*12.);
            Detail(Light,{UX+125.,UY-95.,-2024},{185,72,26},U*12.);
        }
    }
    for (double LY=-96000.; LY<=96000.; LY+=24000.)
    {
        if (GrandPark::Inside(-46660.,LY)) continue;
        for (double LX : {-46800., -46520.})
        for (double PY : {-130., 130.})
            Detail(RoofTimber,{LX,LY+PY,-1910},{26,26,260});
        Box({-46660.,LY,-1775.},{360,360,28},FLinearColor(.90f,.87f,.80f));
        Detail(Clay,{-46660.,LY,-1570.},{400,400,26});
        Detail(Light,{-46660.,LY,-1690.},{260,260,150});
    }
    // Natural organic shoreline boulders (ForestRock.street — NO grey cube rocks!)
    auto* CoastRockMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/RidgeStone.RidgeStone"));
    auto* CoastRocks=Batch(FLinearColor::White,CoastRockMat?CoastRockMat:CityTint);
    if (auto* CRM=ReadStreetMesh(TEXT("ForestRock"),CoastRockMat?CoastRockMat:CityTint)) CoastRocks->SetStaticMesh(CRM);
    CoastRocks->SetCullDistances(30000,52000);
    for (int32 K=0; K<64; ++K)
    {
        const double RX=CoastRng.FRandRange(-52500.f,-48500.f);
        const double RY=CoastRng.FRandRange(-160000.f,160000.f);
        const double RSc=CoastRng.FRandRange(1.8,4.2);
        CoastRocks->AddInstance(FTransform(FRotator(0,CoastRng.FRandRange(0.,360.),0),{RX,RY,-2055},FVector(RSc,RSc*CoastRng.FRandRange(.8,1.3),RSc*CoastRng.FRandRange(.55,.95))),true);
    }
    // Natural rocky coastal breakwater jetties sealing both ends of the West Coast Beach cleanly
    for (double JettyY : {CoastSouth+400., CoastNorth-400.})
    {
        Box({-41200.,JettyY,-1990.},{28500.,260.,110.},FLinearColor(.52f,.51f,.49f));
        for (double JX=-54500.; JX<=-27500.; JX+=950.)
        {
            const double RSc=CoastRng.FRandRange(2.6,4.8);
            CoastRocks->AddInstance(FTransform(FRotator(0,CoastRng.FRandRange(0.,360.),0),{JX,JettyY+CoastRng.FRandRange(-140.f,140.f),-2025.},FVector(RSc,RSc*1.2,RSc*0.85)),true);
        }
    }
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
    // Modern architect-designed double-story residential villas & contemporary townhomes.
    for(int32 Row=0;Row<3;++Row)
    for(int32 Lot=-4;Lot<=4;++Lot)
    {
        const bool LuxuryVilla=Row==2 || (Lot%3==0);
        const double W=LuxuryVilla?2240.:1680.;
        const double DepthX=1460.;
        const double FloorH=385.;
        const double H=FloorH*2.; // Full double-story height (770 cm) on every house!
        const double LotY=Lot>=0 ? 1830.+2670.*Lot : -2020.+3100.*(Lot+1);
        const FVector Base(-11600.-Row*5600.,LotY,-2020);
        auto PlaceHome=[&](UInstancedStaticMeshComponent* Group,double X,double Y,double Z,FVector Size)
        { Detail(Group,Base+FVector(X,Y,Z),Size); };
        const FLinearColor WallPal[]={
            {.91f,.89f,.85f}, // Warm white stucco
            {.84f,.79f,.69f}, // Cream limestone
            {.72f,.76f,.72f}, // Coastal sage
            {.34f,.38f,.43f}  // Modern slate
        };
        const FLinearColor WallColor=WallPal[(Row+FMath::Abs(Lot))%4];
        const FLinearColor TrimColor=((Row+Lot)%2)?FLinearColor(.16f,.18f,.22f):FLinearColor(.36f,.20f,.10f);
        // Manicured lawn & paved stone driveway leading to attached garage
        PlaceHome(Turf,0,0,2,{4000,2630,4});
        PlaceHome(Stone,-1340,-W*0.24,5,{1360,460,6});
        PlaceHome(Stone,-1340,W*0.26,5,{1360,210,6});
        // Ground story main volume + wider cantilevered upper second story
        Box(Base+FVector(0,0,FloorH*.5),{DepthX,W,FloorH},WallColor);
        Box(Base+FVector(-85,0,FloorH+FloorH*.5),{DepthX+170,W+140,FloorH},WallColor);
        // Solid colliding modern slate roof deck + sleek perimeter parapet walls (NO giant yellow sheet!).
        Box(Base+FVector(-85,0,H+22),{DepthX+420,W+420,44},FLinearColor(.17f,.19f,.23f));
        const double ParX=(DepthX+420.)*0.5, ParY=(W+420.)*0.5;
        for (double PS : {-1.,1.})
        {
            Detail(Stone,Base+FVector(-85.+PS*ParX,0.,H+62.),{34.,W+420.,42.});
            Detail(Stone,Base+FVector(-85.,PS*ParY,H+62.),{DepthX+420.,34.,42.});
            Detail(Frame,Base+FVector(-85.+PS*ParX,0.,H+86.),{42.,W+430.,10.});
            Detail(Frame,Base+FVector(-85.,PS*ParY,H+86.),{DepthX+430.,42.,10.});
        }
        // Subtle architectural skylight / mechanical roof feature on non-villa houses for realistic variety.
        if (!LuxuryVilla)
        {
            Box(Base+FVector(80.,-W*0.16,H+76.),{420.,340.,64.},FLinearColor(.24f,.28f,.33f));
            Detail(Dark,Base+FVector(80.,-W*0.16,H+112.),{360.,280.,10.});
            Detail(Steel,Base+FVector(-120.,W*0.24,H+68.),{180.,160.,48.});
        }
        // Floor-to-ceiling illuminated windows with dark mullions on BOTH stories
        for(int32 Floor=0;Floor<2;++Floor)
        {
            const double FrontX=Floor==0?-DepthX*.5-10.:-DepthX*.5-180.;
            const double Z=FloorH*(Floor+0.5)+10.;
            const int32 Bays=LuxuryVilla?3:2;
            for(int32 Bay=0;Bay<Bays;++Bay)
            {
                const double Y=-(W*0.36)+(Bays>1?Bay*(W*0.72/(Bays-1)):0.);
                PlaceHome(Frame,FrontX,Y,Z,{24,290,260});
                PlaceHome((Bay+Floor+Lot)%3?Warm:Dark,FrontX-14.,Y,Z,{10,262,232});
                PlaceHome(Frame,FrontX-22.,Y,Z,{8,10,234});
                PlaceHome(Frame,FrontX-22.,Y,Z,{8,262,10});
            }
        }
        // Solid colliding wrap-around second-story balcony with glass railing & brass handrail
        Box(Base+FVector(-DepthX*.5-310.,0,FloorH+8),{280,W+140,26},FLinearColor(.72f,.69f,.64f));
        PlaceHome(Dark,-DepthX*.5-445.,0,FloorH+68,{10,W+130,96});
        PlaceHome(Brass,-DepthX*.5-445.,0,FloorH+118,{14,W+140,10});
        // Modern garage door + warm front entry porch with recessed soffit lights
        PlaceHome(Frame,-DepthX*.5-14.,-W*0.24,135,{22,360,255});
        PlaceHome(Steel,-DepthX*.5-28.,-W*0.24,135,{10,336,238});
        PlaceHome(Indigo,-DepthX*.5-16.,W*0.26,130,{30,180,252});
        PlaceHome(Warm,-DepthX*.5-26.,W*0.26,262,{36,210,12});
        // Rooftop timber pergola lounge terrace + REAL animated water mini pool on luxury villas
        if (LuxuryVilla)
        {
            // Dark timber deck pad beneath the pergola
            Detail(Frame,Base+FVector(-50.,-W*0.22,H+48.),{740.,720.,10.});
            for(double PSide : {-1.,1.})
            for(double PX : {-360.,260.})
                PlaceHome(Frame,PX,-W*0.22+PSide*340.,H+155,{22,22,220});
            for(int32 Beam=-3;Beam<=3;++Beam)
                PlaceHome(Stone,Beam*95.-50.,-W*0.22,H+272,{18,740,20});
            PlaceHome(Warm,-50.,-W*0.22,H+258,{40,680,10});
            // Lounge sofa seating beneath pergola
            Detail(Stone,Base+FVector(-50.,-W*0.22-140.,H+76.),{360.,95.,42.});
            Detail(Stone,Base+FVector(-50.,-W*0.22+140.,H+76.),{360.,95.,42.});
            // Real animated Tide-water mini swimming pool with travertine border & steps
            const double PoolX=-40., PoolY=W*0.24;
            Box(Base+FVector(PoolX,PoolY,H+52.),{520.,720.,24.},FLinearColor(.84f,.82f,.78f));
            auto* VillaWater=Box(Base+FVector(PoolX,PoolY,H+66.),{430.,630.,8.},FLinearColor(.04f,.66f,.78f));
            VillaWater->GetStaticMeshComponent()->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
            VillaWater->GetStaticMeshComponent()->SetCastShadow(false);
            if (auto* TidePoolMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Tide.Tide")))
                VillaWater->GetStaticMeshComponent()->SetMaterial(0,TidePoolMat);
            else if (Glass) VillaWater->GetStaticMeshComponent()->SetMaterial(0,Glass);
            PlaceHome(Warm,PoolX-240.,PoolY,H+68.,{18.,320.,10.});
        }
        // Perimeter privacy hedges and entry columns
        for(double S : {-1.,1.})
        {
            PlaceHome(Turf,-1480,S*(W*.42),58,{165,560,116});
            PlaceHome(Stone,-DepthX*.5-430.,S*(W*0.48),FloorH*.5,{46,46,FloorH});
        }
        // Mid-floor belt course separating ground & second story cleanly
        Box(Base+FVector(-85,0,FloorH),{DepthX+220,W+220,26},TrimColor);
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
    // Trim road slabs tightly to the actual routed city bounds (X = -26400..342000) — NO dead roads into empty space!
    AddLand(25000,ZoneSix::WestBank,-14000,14000);
    AddLand(-26400,ZoneSix::WestBank,14000,GrandPark::South);
    AddLand(-26400,ZoneSix::WestBank,GrandPark::South+GrandPark::Span,ZoneSix::Limit);
    AddLand(GrandPark::Left+GrandPark::Span,ZoneSix::WestBank,GrandPark::South,GrandPark::South+GrandPark::Span);
    AddLand(-26400,ZoneSix::WestBank,-ZoneSix::Limit,-14000);
    AddLand(ZoneSix::EastBank,342000,-ZoneSix::Limit,ZoneSix::Limit);
    for (int32 Crossing : ZoneSix::Bridges)
    {
        const double Axis=MetroGrid::Cross(Crossing);
        auto* Deck=Box({150000,Axis,-2036},{50400,2300,32},Slate);
        if (GridRoad) Deck->GetStaticMeshComponent()->SetMaterial(0,GridRoad);
        // Entrance portal pylons & guide strips connecting bridge decks seamlessly to both riverbanks.
        for (double BankX : {ZoneSix::WestBank, ZoneSix::EastBank})
        {
            for (double Side : {-1., 1.})
            {
                Detail(Steel,{BankX,Axis+Side*1120.,-1420},{180,180,1200});
                Detail(Ice,{BankX,Axis+Side*1120.,-810},{190,190,48});
            }
            Detail(Stone,{BankX,Axis,-2018},{240,2200,8});
            Detail(Steel,{BankX,Axis,-860},{140,2380,110});
            Detail(Warm,{BankX,Axis,-800},{150,1800,22});
        }
        for(double Side : {-1.,1.})
        {
            const double RailY=Axis+Side*1070;
            Box({150000,RailY,-1940},{50000,52,160},Slate);
            Detail(Warm,{150000,RailY,-1850},{50000,20,10});
            for(double Pier : {137500.,162500.})
            {
                // Soaring H-frame suspension tower with cross-beams and glowing aviation beacon.
                Box({Pier,RailY,1650},{460,390,9400},Slate);
                Bed.Pier(Pier,RailY,460,390);
                Detail(Ice,{Pier,RailY,6380},{480,415,85});
                Detail(Warm,{Pier,RailY,6490},{120,120,90});
                if (Side>0)
                {
                    Detail(Steel,{Pier,Axis,4900},{320,2140,210});
                    Detail(Steel,{Pier,Axis,2100},{300,2140,180});
                }
                // Parabolic cable-stay fans radiating from tower top down to deck edge.
                for(int32 Wire=-9;Wire<=9;++Wire)
                {
                    if (Wire==0) continue;
                    const FVector Anchor(Pier,RailY,5950.);
                    const FVector DeckPt(Pier+Wire*1280.,RailY,-1910.);
                    const FVector Span=DeckPt-Anchor;
                    Steel->AddInstance(FTransform(Span.Rotation(),Anchor+Span*.5,
                        FVector(Span.Size(),28,28)*.01),true);
                }
            }
            // Sweeping parabolic main suspension cable joining the twin towers across mid-span.
            for (int32 Seg=0; Seg<12; ++Seg)
            {
                auto CableZ=[](double U){ return -850.+6800.*FMath::Square(2.*U-1.); };
                const double U0=Seg/12., U1=(Seg+1)/12.;
                const FVector A(137500.+25000.*U0,RailY,CableZ(U0));
                const FVector B(137500.+25000.*U1,RailY,CableZ(U1));
                const FVector Span=B-A;
                Steel->AddInstance(FTransform(Span.Rotation(),(A+B)*.5,FVector(Span.Size(),62,62)*.01),true);
                const FVector DropA(A.X,RailY,-1910.);
                const FVector DSpan=A-DropA;
                Steel->AddInstance(FTransform(DSpan.Rotation(),(A+DropA)*.5,FVector(DSpan.Size(),20,20)*.01),true);
            }
        }
    }
    // Waterfront embankment seawall, sandy shore apron & protective railing on BOTH riverbanks (no naked road edge!).
    for (double BankX : {ZoneSix::WestBank-650., ZoneSix::EastBank+650.})
    {
        const double WaterSide=(BankX<150000.)?1.:-1.;
        const double WallX=BankX+WaterSide*650.;
        auto* Embank=Box({BankX,0,-2032},{1300,ZoneSix::Limit*2.,24},Slate);
        if (GridRoad) Embank->GetStaticMeshComponent()->SetMaterial(0,GridRoad);
        // Solid colliding stone seawall & balustrade segmented between the 4 river bridges so decks stay open!
        TArray<double> Cuts;
        Cuts.Add(-ZoneSix::Limit);
        for (int32 Br : { -18, -9, 5, 15 })
        {
            const double Yc = MetroGrid::Cross(Br);
            Cuts.Add(Yc - 1220.);
            Cuts.Add(Yc + 1220.);
        }
        Cuts.Add(ZoneSix::Limit);
        for (int32 SIdx = 0; SIdx < Cuts.Num(); SIdx += 2)
        {
            const double A = Cuts[SIdx], B = Cuts[SIdx + 1];
            const double Len = B - A;
            if (Len <= 100.) continue;
            const double Mid = (A + B) * 0.5;
            Box({WallX,Mid,-1965},{140,Len,130},Slate);
            Detail(Stone,{WallX,Mid,-1905},{180,Len,26});
            Detail(Brass,{WallX,Mid,-1848},{24,Len,10});
        }
        // Gently sloping natural sandy shoreline apron right outside the seawall into the river.
        auto* RiverSand=Box({WallX+WaterSide*1150.,0,-2085},{2200,ZoneSix::Limit*2.,110},{.83f,.64f,.40f});
        RiverSand->SetActorRotation(FVector(2200.,0.,-WaterSide*145.).Rotation());
        if (SandScan) RiverSand->GetStaticMeshComponent()->SetMaterial(0,SandScan);
        for (int32 K=-20; K<=20; ++K)
        {
            const double LY=K*11500.;
            Detail(Steel,{BankX+WaterSide*580.,LY,-1750},{20,20,540});
            Detail(Ice,{BankX+WaterSide*580.,LY,-1470},{44,44,24});
        }
    }
    // Airport access boulevard connecting the east MetroGrid to the runway zone.
    auto* AirAccess=Box({205000,-150000,-2034},{19000,1900,22},Slate);
    if (GridRoad) AirAccess->GetStaticMeshComponent()->SetMaterial(0,GridRoad);
    Bed.Build(Sky,SandScan);
    // 8 distinct building facade/color pools + cylindrical spires so every block has unique architecture.
    UStaticMesh* CylMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto MakeTowerPool=[&](FLinearColor Color, UMaterialInterface* Mat)
    {
        auto* P=Batch(Color,Mat);
        P->SetCollisionProfileName(TEXT("BlockAll"));
        P->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        P->SetCanEverAffectNavigation(false);
        P->SetCullDistances(105000,150000);
        return P;
    };
    auto* MetroFacade=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/MetroWall.MetroWall"));
    // Every tower pool uses a real windowed facade shader (zero blank solid-colour boxes!).
    UInstancedStaticMeshComponent* TowerPools[]={
        MakeTowerPool(FLinearColor::White,Frontage),                                      // 0: Scanned brick + lit offices
        MakeTowerPool(FLinearColor::White,CurtainGlass),                                  // 1: Reflective curtain-wall glass
        MakeTowerPool(FLinearColor::White,MetroFacade ? MetroFacade : Frontage),          // 2: Glazed bays + masonry spandrels
        MakeTowerPool(FLinearColor::White,Frontage),                                      // 3: Tenement high-rise
        MakeTowerPool(FLinearColor::White,CurtainGlass),                                  // 4: Modern glass tower
        MakeTowerPool(FLinearColor::White,MetroFacade ? MetroFacade : CurtainGlass),      // 5: Mid-century recessed bays
        MakeTowerPool(FLinearColor::White,Frontage),                                      // 6: Brick residential/office
        MakeTowerPool(FLinearColor::White,CurtainGlass)                                   // 7: Glass corporate tower
    };
    UInstancedStaticMeshComponent* CylTowers[]={
        MakeTowerPool(FLinearColor::White,CurtainGlass),
        MakeTowerPool(FLinearColor::White,MetroFacade ? MetroFacade : CurtainGlass)
    };
    for (auto* CP : CylTowers) CP->SetStaticMesh(CylMesh);
    // 8 sculptural iconic skyscraper meshes wrapped in world-space windowed facade shaders.
    const TCHAR* SculptNames[]={
        TEXT("TowerTwist"),TEXT("TowerSail"),TEXT("TowerBurj"),TEXT("TowerOval"),
        TEXT("TowerSlant"),TEXT("TowerDiamond"),TEXT("TowerArc"),TEXT("CivicDome")
    };
    UInstancedStaticMeshComponent* SculptGlass[8]{};
    UInstancedStaticMeshComponent* SculptBay[8]{};
    for (int32 K=0; K<8; ++K)
    {
        auto* SM=ReadStreetMesh(SculptNames[K],CurtainGlass);
        auto* GPool=MakeTowerPool(FLinearColor::White,CurtainGlass);
        if (SM) GPool->SetStaticMesh(SM);
        GPool->SetCastShadow(false);
        SculptGlass[K]=GPool;
        auto* BPool=MakeTowerPool(FLinearColor::White,MetroFacade ? MetroFacade : Frontage);
        if (SM) BPool->SetStaticMesh(SM);
        BPool->SetCastShadow(false);
        SculptBay[K]=BPool;
    }
    auto* Crowns=Batch({.09f,.16f,.21f});
    Crowns->SetCollisionProfileName(TEXT("BlockAll"));
    Crowns->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Crowns->SetCullDistances(65000,105000);
    // Dedicated solid rooftop landing cap pool + crystal turquoise rooftop pool water.
    auto* SolidRoof=Batch({.18f,.21f,.25f});
    SolidRoof->SetCollisionProfileName(TEXT("BlockAll"));
    SolidRoof->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    SolidRoof->SetCullDistances(65000,105000);
    auto* RealTide=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Tide.Tide"));
    auto* PoolWater=Batch({.04f,.68f,.82f},RealTide?RealTide:Glass);
    PoolWater->SetCullDistances(42000,70000);
    // Sculptural curved glass/steel crown shroud & open champagne finned arch crown meshes.
    auto* RoofShroudPool=Batch(FLinearColor::White,CurtainGlass);
    if (auto* RSM=ReadStreetMesh(TEXT("RoofShroud"),CurtainGlass)) RoofShroudPool->SetStaticMesh(RSM);
    RoofShroudPool->SetCastShadow(false);
    RoofShroudPool->SetCullDistances(65000,115000);
    auto* RoofArchPool=Batch({.90f,.86f,.78f});
    if (auto* RAM=ReadStreetMesh(TEXT("RoofArchCrown"),CityTint)) RoofArchPool->SetStaticMesh(RAM);
    RoofArchPool->SetCastShadow(false);
    RoofArchPool->SetCullDistances(65000,115000);
    auto* Lawns=Batch(FLinearColor::White,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Meadow.Meadow")));
    auto* BarkLeaves=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Woodland.Woodland"));
    UInstancedStaticMeshComponent* ForestPools[4];
    for(int32 I=0;I<4;++I)
    {
        auto* Species=Batch(FLinearColor::White,BarkLeaves);
        Species->SetStaticMesh(ReadStreetMesh(FString::Printf(TEXT("Wood%d"),I),BarkLeaves));
        Species->SetCastShadow(false);
        Species->SetEvaluateWorldPositionOffset(true);
        Species->SetWorldPositionOffsetDisableDistance(10000);
        Species->SetCullDistances(30000,52000);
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
    for(int32 I=0;I<2000;++I)
    {
        const double X=CanopyRng.FRandRange(-84000,119000), Y=CanopyRng.FRandRange(204500,230000);
        const double Z=ZoneSix::Ridge(X,Y);
        if (Z<12800) Plant(X,Y,Z,true);
    }
    for(int32 I=0;I<3000;++I)
    {
        const double X=CanopyRng.FRandRange(-55400,31400), Y=CanopyRng.FRandRange(34700,121300);
        if (FMath::Abs(X-GrandPark::AlongX(Y))<1030 || FMath::Abs(Y-GrandPark::AlongY(X))<1030) continue;
        // Keep a wide clear corridor around the elevated flyover, curve, slip ramps & downward metro lane (zero trees poking through!)
        if (FMath::Abs(X-(-3000.))<1950. || FMath::Abs(Y-123000.)<2400.) continue;
        if (X>-6000. && X<30000. && Y>96000.) continue;
        const double Density=.5+.26*FMath::Sin(X*.00042)+.24*FMath::Sin(Y*.00031+X*.0002);
        if (CanopyRng.FRand()<Density) Plant(X,Y,GrandPark::Height(X,Y),Density>.84);
    }
    // Realistic multi-lobed leafy bushes (LeafBush.street) + scanned organic boulders (ForestRock.street) — zero egg spheres or cube rocks!
    auto* LeafMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/MarketLeaves.MarketLeaves"));
    auto* RockMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/RidgeStone.RidgeStone"));
    auto* BushMesh=ReadStreetMesh(TEXT("LeafBush"),LeafMat?LeafMat:CityTint);
    auto* RockMesh=ReadStreetMesh(TEXT("ForestRock"),RockMat?RockMat:CityTint);
    auto* BushDark=Batch({.08f,.28f,.09f},LeafMat?LeafMat:CityTint);
    if (BushMesh) BushDark->SetStaticMesh(BushMesh);
    BushDark->SetCullDistances(26000,45000);
    auto* BushBright=Batch({.16f,.42f,.12f},LeafMat?LeafMat:CityTint);
    if (BushMesh) BushBright->SetStaticMesh(BushMesh);
    BushBright->SetCullDistances(26000,45000);
    auto* ForestRocks=Batch(FLinearColor::White,RockMat?RockMat:CityTint);
    if (RockMesh) ForestRocks->SetStaticMesh(RockMesh);
    ForestRocks->SetCollisionProfileName(TEXT("BlockAll"));
    ForestRocks->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    ForestRocks->SetCullDistances(26000,45000);
    auto* WildBloom=Batch({.95f,.76f,.22f});
    WildBloom->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    WildBloom->SetCullDistances(16000,28000);
    for (int32 I=0; I<1600; ++I)
    {
        const double BX=CanopyRng.FRandRange(-55000.,31000.);
        const double BY=CanopyRng.FRandRange(35000.,120500.);
        if (FMath::Abs(BX-GrandPark::AlongX(BY))<900 || FMath::Abs(BY-GrandPark::AlongY(BX))<900) continue;
        if (FMath::Abs(BX-(-3000.))<1950. || FMath::Abs(BY-123000.)<2400.) continue;
        if (BX>-6000. && BX<30000. && BY>96000.) continue;
        const double BZ=GrandPark::Height(BX,BY)-2020.;
        const double Yaw=CanopyRng.FRandRange(0.,360.);
        const double BSc=CanopyRng.FRandRange(1.45,3.25);
        // Organic multi-cluster leafy shrubs + occasional low fern-like Wood0 cluster for maximum realism.
        (I%2?BushDark:BushBright)->AddInstance(FTransform(FRotator(0,Yaw,0),FVector(BX,BY,BZ-6.),FVector(BSc,BSc*CanopyRng.FRandRange(.85,1.2),BSc*CanopyRng.FRandRange(.85,1.35))),true);
        if (I%5==0)
            ForestPools[0]->AddInstance(FTransform(FRotator(0,Yaw+45.,0),FVector(BX+140.,BY-80.,BZ-12.),FVector(.52,.52,.28)),true);
        if (I%6==0)
        {
            const double RSc=CanopyRng.FRandRange(1.6,3.4);
            ForestRocks->AddInstance(FTransform(FRotator(0,Yaw,0),FVector(BX+180.,BY-90.,BZ-14.),FVector(RSc,RSc*CanopyRng.FRandRange(.8,1.2),RSc*CanopyRng.FRandRange(.7,1.1))),true);
        }
        if (I%9==0)
            Detail(WildBloom,{BX+65.,BY+55.,BZ+BSc*32.},{34.,34.,22.});
    }
    // === MULTI-LEVEL HIGHWAY INTERCHANGE FLYOVER (ZERO OBSTACLES, CLEAR ABOVE ALL FOREST HILLS!) ===
    // Exact centerlines: AVE 02 = X=-3000, Cross(13) = Y=123000, AVE 13 = X=195000.
    // GrandPark hill peak along X=-3000 is +1525cm -> FlyZ = 2650cm guarantees 11.2m+ clearance everywhere!
    // Road top surface is EXACTLY Z = -2020.0. Uses real scanned asphalt (Pavement/HarborRain) — ZERO sidewalk tiles or midair crosswalks!
    auto AddFlyoverDeck=[&](const FVector& A, const FVector& B, double Width, bool bMedian=true, bool bDrawLines=true, bool bBarriers=true,
        bool bLeftBarrier=true, bool bRightBarrier=true, double Overlap=70.)
    {
        const FVector Span=B-A;
        const double Len=Span.Size();
        const FRotator Rot=Span.Rotation();
        // Shift deck down by half-thickness (24cm) so passed points A & B are the EXACT driving surface Z!
        // Pure deep charcoal-black asphalt (CityTint) — ZERO orange sidewalk tiles or midair crosswalks anywhere!
        const FVector Mid=(A+B)*.5 - FVector(0.,0.,24.);
        auto* Deck=Box(Mid,{Len+Overlap,Width,48.},FLinearColor(.048f,.054f,.065f));
        Deck->SetActorRotation(Rot);
        // Solid concrete outer jersey barriers (individually togglable so off-ramp forks stay 100% OPEN!)
        for (int32 SI=0; SI<2; ++SI)
        {
            const double Side=(SI==0)?-1.:1.;
            const bool WantWall=bBarriers && (SI==0?bLeftBarrier:bRightBarrier);
            if (WantWall)
            {
                const FVector RailOff=Rot.RotateVector(FVector(0.,Side*(Width*0.5-28.),58.));
                auto* Barrier=Box(Mid+RailOff,{Len+Overlap,52.,92.},FLinearColor(.76f,.77f,.79f));
                Barrier->SetActorRotation(Rot);
            }
            if (bDrawLines)
            {
                // Crisp solid white shoulder edge line
                const FVector EdgeOff=Rot.RotateVector(FVector(0.,Side*(Width*0.5-98.),26.5));
                Light->AddInstance(FTransform(Rot,Mid+EdgeOff,FVector((Len+Overlap)*.01,.11,.02)),true);
                // Solid double-yellow center median edge lines (for divided highway)
                if (bMedian)
                {
                    const FVector MedLine=Rot.RotateVector(FVector(0.,Side*58.,26.5));
                    Brass->AddInstance(FTransform(Rot,Mid+MedLine,FVector((Len+Overlap)*.01,.10,.02)),true);
                }
            }
        }
        // Realistic dashed white lane-divider stripes along EVERY highway leg & curve!
        if (bDrawLines && Len>400.)
        {
            const double Step=560.;
            const int32 Dashes=FMath::Max(1,int32(Len/Step));
            for (int32 D=0; D<Dashes; ++D)
            {
                const double U=(D+0.5)/Dashes;
                const FVector Pt=FMath::Lerp(A,B,U)+FVector(0.,0.,2.5);
                if (bMedian && Width>=1400.)
                {
                    for (double Side : {-1.,1.})
                        Light->AddInstance(FTransform(Rot,Pt+Rot.RotateVector(FVector(0.,Side*(Width*0.27),0.)),FVector(2.2,.10,.02)),true);
                }
                else
                {
                    Light->AddInstance(FTransform(Rot,Pt,FVector(2.0,.10,.02)),true);
                }
            }
        }
        // Central concrete jersey median divider separating opposing directions cleanly
        if (bMedian && Width>=1400.)
        {
            auto* Med=Box(Mid+Rot.RotateVector(FVector(0.,0.,44.)),{Len+Overlap,44.,64.},FLinearColor(.72f,.73f,.75f));
            Med->SetActorRotation(Rot);
        }
        return Deck;
    };
    auto AddPierUnder=[&](double X, double Y, double DeckTopZ, double HalfW, bool bAlongX=false)
    {
        // Pier strictly TERMINATES BELOW DeckTopZ - 52 so ZERO concrete ever pokes through the road surface!
        const double GroundZ=GrandPark::Inside(X,Y)?(GrandPark::Height(X,Y)-2020.):-2020.;
        const double TopZ=DeckTopZ-52.;
        const double ColH=TopZ-GroundZ;
        if (ColH<140.) return;
        for (double PS : {-1.,1.})
        {
            const double PX=bAlongX?X:(X+PS*HalfW*0.58);
            const double PY=bAlongX?(Y+PS*HalfW*0.58):Y;
            Box({PX,PY,GroundZ+ColH*0.5},{155.,155.,ColH},FLinearColor(.62f,.64f,.66f));
        }
        Detail(Stone,{X,Y,TopZ-38.},{bAlongX?210.:HalfW*1.6,bAlongX?HalfW*1.6:210.,84.});
    };
    constexpr double FlyZ=2650.; // Exact driving surface height (26.5m above sea level, 11.2m+ above forest hills!)
    constexpr double FlyW=1680.;
    const double WestAveX=MetroGrid::Avenue(0);    // -21000 (not used by ring)
    (void)WestAveX;
    const double SouthAveX=MetroGrid::Avenue(1);   // -3000 (AVE 02)
    const double NorthStY=MetroGrid::Cross(13);    // +123000 (N 13 ST)
    const double EastAveX=MetroGrid::Avenue(12);   // +195000 (AVE 13)
    const double SouthStY=MetroGrid::Cross(-19);   // -177000 (S 19 ST — dead-center street, north of Liberty Island!)
    constexpr double CurveR=7200.;
    auto AddCornerCurve=[&](const FVector& Ctr, double StartAng, double EndAng)
    {
        constexpr int32 CSegs=16;
        for (int32 S=0; S<CSegs; ++S)
        {
            const double A0=FMath::Lerp(StartAng,EndAng,S/double(CSegs));
            const double A1=FMath::Lerp(StartAng,EndAng,(S+1)/double(CSegs));
            const FVector P0=Ctr+FVector(FMath::Cos(A0)*CurveR,FMath::Sin(A0)*CurveR,0.);
            const FVector P1=Ctr+FVector(FMath::Cos(A1)*CurveR,FMath::Sin(A1)*CurveR,0.);
            AddFlyoverDeck(P0,P1,FlyW+30.,true,true,true,true,true,180.);
            if (S%4==2) AddPierUnder((P0.X+P1.X)*.5,(P0.Y+P1.Y)*.5,FlyZ,220.,false);
        }
    };
    // === CLOSED 4-SIDED INTERCONNECTED PERIMETER HIGHWAY RING (ZERO DEAD ENDS ANYWHERE!) ===
    // 1. Midtown South Ramp UP (AVE 02 Y=+16400 -> +42000) & North Forest Viaduct (+42000 -> +115800)
    AddFlyoverDeck(FVector(SouthAveX,16400.,-2020.),FVector(SouthAveX,42000.,FlyZ),FlyW);
    for (double PY=22000.; PY<=38000.; PY+=5400.)
        AddPierUnder(SouthAveX,PY,-2020.+((PY-16400.)/25600.)*(FlyZ+2020.),FlyW*0.5,false);
    AddFlyoverDeck(FVector(SouthAveX,42000.,FlyZ),FVector(SouthAveX,92000.,FlyZ),FlyW);
    AddFlyoverDeck(FVector(SouthAveX,92000.,FlyZ),FVector(SouthAveX,99500.,FlyZ),FlyW,true,true,true,true,false,80.); // Open for Loop A
    AddFlyoverDeck(FVector(SouthAveX,99500.,FlyZ),FVector(SouthAveX,NorthStY-CurveR,FlyZ),FlyW);
    // 2. NW 90-deg Curve -> North Express Viaduct (Cross(13)=123000, open for Loop B at X=145000..151500)
    AddCornerCurve(FVector(SouthAveX+CurveR,NorthStY-CurveR,FlyZ),PI,PI*0.5);
    AddFlyoverDeck(FVector(SouthAveX+CurveR,NorthStY,FlyZ),FVector(145000.,NorthStY,FlyZ),FlyW);
    AddFlyoverDeck(FVector(145000.,NorthStY,FlyZ),FVector(151500.,NorthStY,FlyZ),FlyW,true,true,true,true,false,80.); // Open for Loop B
    AddFlyoverDeck(FVector(151500.,NorthStY,FlyZ),FVector(EastAveX-CurveR,NorthStY,FlyZ),FlyW);
    // 3. NE 90-deg Curve -> East Bank Express Viaduct (AVE 13 = 195000, Y=+115800 -> -169800)
    AddCornerCurve(FVector(EastAveX-CurveR,NorthStY-CurveR,FlyZ),PI*0.5,0.);
    AddFlyoverDeck(FVector(EastAveX,NorthStY-CurveR,FlyZ),FVector(EastAveX,SouthStY+CurveR,FlyZ),FlyW);
    for (double PY=NorthStY-16000.; PY>=SouthStY+16000.; PY-=18000.)
    {
        AddPierUnder(EastAveX,PY,FlyZ,FlyW*0.5,false);
        for (double PS : {-1.,1.})
        {
            Detail(Steel,{EastAveX+PS*(FlyW*0.5+14.),PY,FlyZ+310.},{18.,18.,620.});
            Detail(Warm,{EastAveX+PS*(FlyW*0.5-65.),PY,FlyZ+620.},{72.,58.,22.});
        }
    }
    // 4. SE 90-deg Curve -> South Riverfront Express Viaduct (Cross(-19)=-177000, crossing Grand River!)
    AddCornerCurve(FVector(EastAveX-CurveR,SouthStY+CurveR,FlyZ),0.,-PI*0.5);
    AddFlyoverDeck(FVector(EastAveX-CurveR,SouthStY,FlyZ),FVector(SouthAveX+CurveR,SouthStY,FlyZ),FlyW);
    for (double PX=EastAveX-16000.; PX>=SouthAveX+16000.; PX-=18000.)
    {
        AddPierUnder(PX,SouthStY,FlyZ,FlyW*0.5,true);
        for (double PS : {-1.,1.})
        {
            Detail(Steel,{PX,SouthStY+PS*(FlyW*0.5+14.),FlyZ+310.},{18.,18.,620.});
            Detail(Warm,{PX,SouthStY+PS*(FlyW*0.5-65.),FlyZ+620.},{58.,72.,22.});
        }
    }
    // 5. SW 90-deg Curve -> South-West Midtown Approach Viaduct (AVE 02 = -3000, Y=-169800 -> -42000) -> Ramp DOWN flush into Midtown (-16400)!
    AddCornerCurve(FVector(SouthAveX+CurveR,SouthStY+CurveR,FlyZ),-PI*0.5,-PI);
    AddFlyoverDeck(FVector(SouthAveX,SouthStY+CurveR,FlyZ),FVector(SouthAveX,-42000.,FlyZ),FlyW);
    for (double PY=SouthStY+16000.; PY<=-48000.; PY+=18000.)
    {
        AddPierUnder(SouthAveX,PY,FlyZ,FlyW*0.5,false);
        for (double PS : {-1.,1.})
        {
            Detail(Steel,{SouthAveX+PS*(FlyW*0.5+14.),PY,FlyZ+310.},{18.,18.,620.});
            Detail(Warm,{SouthAveX+PS*(FlyW*0.5-65.),PY,FlyZ+620.},{72.,58.,22.});
        }
    }
    AddFlyoverDeck(FVector(SouthAveX,-42000.,FlyZ),FVector(SouthAveX,-16400.,-2020.),FlyW);
    for (double PY=-38000.; PY<=-22000.; PY+=5400.)
        AddPierUnder(SouthAveX,PY,-2020.+((FMath::Abs(PY)-16400.)/25600.)*(FlyZ+2020.),FlyW*0.5,false);
    // 6. Layered multi-level Spaghetti-Junction curved slip-ramps (pure black asphalt + horizontal exit tangent!)
    //    Loop A: Exits horizontally flush from east edge of NS viaduct (X=-2160, Y=94000, Z=FlyZ) -> Cross(13) (X=29000)
    const int32 LoopSegs=16;
    for (int32 S=0; S<LoopSegs; ++S)
    {
        auto LoopPt=[&](double t)
        {
            const double P0x=SouthAveX+840., P0y=94000., P0z=FlyZ;
            const double P1x=SouthAveX+3200., P1y=114000., P1z=FlyZ;
            const double P2x=16000., P2y=121500., P2z=920.;
            const double P3x=29000., P3y=NorthStY, P3z=-2020.;
            const double u=1.-t;
            return FVector(
                u*u*u*P0x + 3*u*u*t*P1x + 3*u*t*t*P2x + t*t*t*P3x,
                u*u*u*P0y + 3*u*u*t*P1y + 3*u*t*t*P2y + t*t*t*P3y,
                u*u*u*P0z + 3*u*u*t*P1z + 3*u*t*t*P2z + t*t*t*P3z);
        };
        const FVector Q0=LoopPt(S/double(LoopSegs)), Q1=LoopPt((S+1)/double(LoopSegs));
        // Keep left barrier open on first 2 segments so Loop A peels smoothly off the main viaduct lane!
        AddFlyoverDeck(Q0,Q1,780.,false,true,S<LoopSegs-1,S>=2,true,170.);
        if (S==4 || S==8 || S==12) AddPierUnder((Q0.X+Q1.X)*.5,(Q0.Y+Q1.Y)*.5,(Q0.Z+Q1.Z)*.5,190.,false);
    }
    //    Loop B: Exits horizontally flush from south edge of EW viaduct (X=147500) -> AVE 11 (X=177000, Y=102000)
    for (int32 S=0; S<LoopSegs; ++S)
    {
        auto LoopE=[&](double t)
        {
            const double P0x=147500., P0y=NorthStY-840., P0z=FlyZ;
            const double P1x=168000., P1y=121000., P1z=FlyZ;
            const double P2x=176000., P2y=114000., P2z=420.;
            const double P3x=177000., P3y=102000., P3z=-2020.;
            const double u=1.-t;
            return FVector(
                u*u*u*P0x + 3*u*u*t*P1x + 3*u*t*t*P2x + t*t*t*P3x,
                u*u*u*P0y + 3*u*u*t*P1y + 3*u*t*t*P2y + t*t*t*P3y,
                u*u*u*P0z + 3*u*u*t*P1z + 3*u*t*t*P2z + t*t*t*P3z);
        };
        const FVector Q0=LoopE(S/double(LoopSegs)), Q1=LoopE((S+1)/double(LoopSegs));
        AddFlyoverDeck(Q0,Q1,780.,false,true,S<LoopSegs-1,S>=2,true,170.);
        if (S==4 || S==8 || S==12) AddPierUnder((Q0.X+Q1.X)*.5,(Q0.Y+Q1.Y)*.5,(Q0.Z+Q1.Z)*.5,190.,true);
    }
    // 7. Tall clear overhead highway gantry signs (6.8m ABOVE deck — zero clearance obstacle!)
    for (const FVector& GP : {FVector(SouthAveX,18800.,-1050.), FVector(EastAveX-3200.,NorthStY,-1050.)})
    {
        const bool AlongX=(GP.Y>100000.);
        const FVector PostOff=AlongX?FVector(0.,FlyW*0.5+95.,-480.):FVector(FlyW*0.5+95.,0.,-480.);
        Detail(Steel,GP+PostOff,{30.,30.,960.});
        Detail(Steel,GP-PostOff,{30.,30.,960.});
        Detail(Steel,GP,{AlongX?34.:FlyW+210.,AlongX?FlyW+210.:34.,42.});
        Detail(Turf,GP+FVector(0.,0.,95.),{AlongX?22.:980.,AlongX?980.:22.,180.});
        Detail(Light,GP+FVector(0.,0.,188.),{AlongX?24.:990.,AlongX?990.:24.,14.});
    }
    // Twin concrete viaduct piers & overhead highway LED streetlights along both flyover legs
    for (double PY=44000.; PY<=114000.; PY+=11500.)
    {
        AddPierUnder(SouthAveX,PY,FlyZ,FlyW*0.5,false);
        for (double PS : {-1.,1.})
        {
            Detail(Steel,{SouthAveX+PS*(FlyW*0.5+14.),PY,FlyZ+310.},{18.,18.,620.});
            Detail(Warm,{SouthAveX+PS*(FlyW*0.5-65.),PY,FlyZ+620.},{72.,58.,22.});
        }
    }
    for (double PX=10000.; PX<=164000.; PX+=12000.)
    {
        AddPierUnder(PX,NorthStY,FlyZ,FlyW*0.5,true);
        for (double PS : {-1.,1.})
        {
            Detail(Steel,{PX,NorthStY+PS*(FlyW*0.5+14.),FlyZ+310.},{18.,18.,620.});
            Detail(Warm,{PX,NorthStY+PS*(FlyW*0.5-65.),FlyZ+620.},{58.,72.,22.});
        }
    }
    // Two scenic forest mini lakes clear of the flyover & Loop A, using organic scanned boulders (NO floating grey cubes!).
    struct FMiniLake { double X, Y, RX, RY; };
    const FMiniLake Lakes[]={
        {-28000., 72000., 7200., 5200.},
        { 14000., 58000., 5600., 4200.}
    };
    auto* LakeWaterMat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Tide.Tide"));
    for (const auto& LK : Lakes)
    {
        const double LakeZ=GrandPark::Height(LK.X,LK.Y)-2020.+35.;
        // Natural sandy/pebbly shoreline bed rim
        auto* Bank=Box({LK.X,LK.Y,LakeZ-28.},{LK.RX*1.10,LK.RY*1.10,26.},{.74f,.64f,.45f});
        if (SandScan) Bank->GetStaticMeshComponent()->SetMaterial(0,SandScan);
        // Crystal lake water plane (non-blocking for pawn so you can wade/swim!)
        auto* Water=Box({LK.X,LK.Y,LakeZ+4.},{LK.RX,LK.RY,16.},{.04f,.44f,.56f});
        Water->GetStaticMeshComponent()->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
        Water->GetStaticMeshComponent()->SetCastShadow(false);
        if (LakeWaterMat) Water->GetStaticMeshComponent()->SetMaterial(0,LakeWaterMat);
        else if (Glass) Water->GetStaticMeshComponent()->SetMaterial(0,Glass);
        // Organic ForestRock boulders & LeafBush shrubs hugging the shoreline snugly (zero floating cube rocks!)
        for (int32 K=0; K<32; ++K)
        {
            const double A=K*2.*PI/32.;
            const double RX=LK.X+LK.RX*0.49*FMath::Cos(A);
            const double RY=LK.Y+LK.RY*0.49*FMath::Sin(A);
            const double RZ=LakeZ-12.;
            if (K%3==0)
                ForestRocks->AddInstance(FTransform(FRotator(0,FMath::RadiansToDegrees(A),0),{RX,RY,RZ},FVector(2.2,1.8,1.1)),true);
            else
                Detail((K%2?BushDark:BushBright),{RX,RY,RZ+38.},{230.,210.,145.});
        }
        // Small wooden viewing pier extending over the lake edge
        Box({LK.X-LK.RX*0.44,LK.Y,LakeZ+48.},{1400.,420.,22.},Slate);
        Detail(Stone,{LK.X-LK.RX*0.44,LK.Y,LakeZ+62.},{1400.,400.,8.});
        for (double PS : {-1.,1.})
            Detail(Brass,{LK.X-LK.RX*0.44,LK.Y+PS*195.,LakeZ+115.},{1400.,10.,8.});
    }
    // === CLOSED CONTINUOUS DOUBLE-TRACK METROPOLITAN RAIL RING LOOP (ZERO DEAD ENDS!) ===
    // North (Y=128000) -> East (X=332000) -> South (Y=-216000) -> West promenade (X=-24500) -> North!
    constexpr double RailZ = -2060.;
    constexpr double RailW = -24500., RailE = 332000., RailS = -216000., RailN = 128000.;
    auto AddRailSegment=[&](double X0, double Y0, double X1, double Y1)
    {
        const bool AlongX=FMath::Abs(X1-X0)>FMath::Abs(Y1-Y0);
        const double Len=AlongX?FMath::Abs(X1-X0):FMath::Abs(Y1-Y0);
        const double MX=(X0+X1)*0.5, MY=(Y0+Y1)*0.5;
        // Concrete retaining walls framing the sunken rail trench
        for (double WallS : {-1.,1.})
            Box({AlongX?MX:MX+WallS*720.,AlongX?MY+WallS*720.:MY,RailZ+95.},{AlongX?Len:90.,AlongX?90.:Len,240.},FLinearColor(.68f,.70f,.72f));
        // Wide gravel ballast bed + twin standard-gauge tracks
        Box({MX,MY,RailZ-16.},{AlongX?Len:1380.,AlongX?1380.:Len,28.},FLinearColor(.24f,.24f,.25f));
        for (double TrackOff : {-400., 400.})
        {
            for (double Gauge : {-72., 72.})
                Detail(Steel,{AlongX?MX:MX+TrackOff+Gauge,AlongX?MY+TrackOff+Gauge:MY,RailZ+8.},{AlongX?Len:16.,AlongX?16.:Len,18.});
            for (double Pos=(AlongX?FMath::Min(X0,X1):FMath::Min(Y0,Y1)); Pos<=(AlongX?FMath::Max(X0,X1):FMath::Max(Y0,Y1)); Pos+=260.)
                Detail(Frame,{AlongX?Pos:MX+TrackOff,AlongX?MY+TrackOff:Pos,RailZ-1.},{AlongX?28.:275.,AlongX?275.:28.,12.});
        }
        // Overhead electric catenary portal arches spanning BOTH tracks
        for (double Pos=(AlongX?FMath::Min(X0,X1):FMath::Min(Y0,Y1)); Pos<=(AlongX?FMath::Max(X0,X1):FMath::Max(Y0,Y1)); Pos+=7200.)
        {
            if (AlongX)
            {
                Detail(Steel,{Pos,MY-680.,RailZ+330.},{24.,24.,660.});
                Detail(Steel,{Pos,MY+680.,RailZ+330.},{24.,24.,660.});
                Detail(Steel,{Pos,MY,RailZ+645.},{20.,1380.,18.});
            }
            else
            {
                Detail(Steel,{MX-680.,Pos,RailZ+330.},{24.,24.,660.});
                Detail(Steel,{MX+680.,Pos,RailZ+330.},{24.,24.,660.});
                Detail(Steel,{MX,Pos,RailZ+645.},{1380.,20.,18.});
            }
        }
    };
    AddRailSegment(RailW,RailN,RailE,RailN); // North Forest & River line
    AddRailSegment(RailE,RailN,RailE,RailS); // East Bank & Airport Express line
    AddRailSegment(RailE,RailS,RailW,RailS); // South Harbor & Liberty line
    AddRailSegment(RailW,RailS,RailW,RailN); // West Coast Boardwalk line
    // River rail trestle piers across Grand River on BOTH North & South crossings!
    for (double RY : {RailN, RailS})
        for (double PX=132000.; PX<=168000.; PX+=9000.)
            Box({PX,RY,RailZ-180.},{260.,1360.,420.},Slate);
    // 4 Connected Metropolitan Interchange Stations (North, East, South & West Coast)!
    auto AddMetroStation=[&](double SX, double SY, bool AlongX)
    {
        const double Len=16000.;
        Box({AlongX?SX:SX-940.,AlongX?SY-940.:SY,RailZ+55.},{AlongX?Len:520.,AlongX?520.:Len,110.},Slate);
        Detail(Stone,{AlongX?SX:SX-940.,AlongX?SY-940.:SY,RailZ+112.},{AlongX?Len:540.,AlongX?540.:Len,12.});
        Detail(Frame,{AlongX?SX:SX-960.,AlongX?SY-960.:SY,RailZ+425.},{AlongX?Len-400.:520.,AlongX?520.:Len-400.,20.});
        Detail(Dark,{AlongX?SX:SX-960.,AlongX?SY-960.:SY,RailZ+438.},{AlongX?Len-600.:480.,AlongX?480.:Len-600.,8.});
        Detail(Warm,{AlongX?SX:SX-860.,AlongX?SY-860.:SY,RailZ+408.},{AlongX?Len-1200.:24.,AlongX?24.:Len-1200.,8.});
    };
    AddMetroStation(-3000.,RailN,true);    // Grand Park Interchange Station
    AddMetroStation(RailE,0.,false);       // East Bank / Airport Station
    AddMetroStation(150000.,RailS,true);   // South Harbor Station
    AddMetroStation(RailW,0.,false);       // West Coast Beach Station
    auto* LampPosts=Batch({.13f,.18f,.205f});
    auto* Globes=Batch({3.6f,1.55f,.48f},Lamp);
    LampPosts->SetCullDistances(20000,32000);
    Globes->SetCullDistances(20000,32000);
    FRandomStream BlocksRng(8023);
    // Helper: turns ANY empty/open MetroGrid block into a vibrant Meals/Cafe Plaza, Shopping Galleria,
    // Botanical Garden Park, or Market Fountain Square — ZERO barren concrete rectangles!
    auto BuildLifestylePlaza=[&](double CX, double CY, double BW, double BD, int32 Theme)
    {
        // Keep clear of Grand River, Runway, Mountains, Grand Park hills, flyover ramp & downward metro trench
        if (ZoneSix::Water(CX,CY) || ZoneSix::Water(CX-BW*.4,CY) || ZoneSix::Water(CX+BW*.4,CY)) return;
        if (ZoneSix::Runway(CX,CY) || ZoneSix::Mountains(CX,CY) || GrandPark::Inside(CX,CY)) return;
        if (FMath::Abs(CY-128000.)<2400.) return;
        if (FMath::Abs(CX-(-3000.))<1900. && CY>14000. && CY<126000.) return;
        const double W=FMath::Max(4000.,BW-2200.);
        const double D=FMath::Max(3200.,BD-1900.);
        const double GroundZ=-2020.;
        // Clean paved travertine/stone curb border framing every block off the roads
        Detail(RoofPaver,{CX,CY,GroundZ+8.},{W,D,16.});
        for (double PS : {-1.,1.})
        {
            Detail(Stone,{CX+PS*(W*.5-30.),CY,GroundZ+24.},{60.,D,32.});
            Detail(Stone,{CX,CY+PS*(D*.5-30.),GroundZ+24.},{W,60.,32.});
        }
        if (Theme==0)
        {
            // === THEME 0: OUTDOOR DINING, FOOD COURT & CAFE PROMENADE ===
            // Lush perimeter lawn strips & leafy hedges
            Detail(RoofGrass,{CX,CY-D*.42,GroundZ+18.},{W*.92,D*.12,12.});
            Detail(RoofGrass,{CX,CY+D*.42,GroundZ+18.},{W*.92,D*.12,12.});
            // Central warm teak timber alfresco dining deck
            Detail(RoofTimber,{CX,CY,GroundZ+20.},{W*.62,D*.46,16.});
            // 3 sleek glass-and-timber restaurant/cafe pavilions along the north edge
            for (int32 K=-1; K<=1; ++K)
            {
                const double PX=CX+K*(W*.28), PY=CY+D*.24;
                const double PW=W*.22, PD=D*.24;
                Box({PX,PY,GroundZ+180.},{PW,PD,340.},FLinearColor(.92f,.90f,.86f));
                Detail(Dark,{PX,PY-PD*.5-8.,GroundZ+155.},{PW*.86,16.,245.});
                Detail(Warm,{PX,PY-PD*.5-14.,GroundZ+282.},{PW*.90,26.,18.});
                // Cantilevered cafe awning & warm fascia glow
                Detail((K==-1?Clay:(K==0?Brass:Turf)),{PX,PY-PD*.5-95.,GroundZ+265.},{PW*1.04,190.,18.});
                Detail(Frame,{PX,PY,GroundZ+358.},{PW+80.,PD+80.,24.});
                Detail(RoofGrass,{PX,PY,GroundZ+376.},{PW*.78,PD*.72,12.});
            }
            // Outdoor dining umbrella tables & chairs across the timber terrace
            for (int32 TX=-2; TX<=2; ++TX)
            for (int32 TY=-1; TY<=0; ++TY)
            {
                const double UX=CX+TX*(W*.115), UY=CY-D*.06+TY*(D*.16);
                Detail(Steel,{UX,UY,GroundZ+115.},{10.,10.,190.});
                Detail((FMath::Abs(TX+TY)%3==0?Clay:(FMath::Abs(TX+TY)%3==1?Ice:Brass)),{UX,UY,GroundZ+212.},{210.,210.,22.},TX*25.);
                Detail(Stone,{UX,UY,GroundZ+58.},{95.,95.,12.});
                Detail(RoofTimber,{UX-62.,UY,GroundZ+42.},{36.,42.,28.});
                Detail(RoofTimber,{UX+62.,UY,GroundZ+42.},{36.,42.,28.});
            }
            // Accent trees & leafy shrub beds framing the cafe corners
            for (double SX : {-1.,1.}) for (double SY : {-1.,1.})
            {
                Plant(CX+SX*W*.42,CY+SY*D*.38,6.,false);
                Detail((SX>0?BushBright:BushDark),{CX+SX*W*.34,CY+SY*D*.38,GroundZ+52.},{190.,160.,95.});
            }
        }
        else if (Theme==1)
        {
            // === THEME 1: OPEN-AIR SHOPPING GALLERIA & COURTYARD FOUNTAIN ===
            // Sleek 2-story L-shaped glass-front retail mall wing wrapping a bright central courtyard
            const double WingW=W*.86, WingD=D*.26;
            const double NorthY=CY+D*.28;
            Box({CX,NorthY,GroundZ+320.},{WingW,WingD,620.},FLinearColor(.88f,.89f,.91f));
            Detail(Frame,{CX,NorthY,GroundZ+642.},{WingW+60.,WingD+60.,34.});
            // Glowing modern boutique storefront bays across both floors
            for (int32 Shop=-3; Shop<=3; ++Shop)
            {
                const double SX=CX+Shop*(WingW/7.4);
                const double SW=(WingW/8.6);
                Detail(Dark,{SX,NorthY-WingD*.5-10.,GroundZ+165.},{SW,18.,280.});
                Detail(Dark,{SX,NorthY-WingD*.5-10.,GroundZ+465.},{SW,18.,210.});
                // Colorful boutique fascia signage bar
                auto* SignMat=(FMath::Abs(Shop)%4==0)?Ice:(FMath::Abs(Shop)%4==1)?Brass:(FMath::Abs(Shop)%4==2)?Clay:Turf;
                Detail(SignMat,{SX,NorthY-WingD*.5-22.,GroundZ+318.},{SW*1.04,28.,36.});
                Detail(Warm,{SX,NorthY-WingD*.5-26.,GroundZ+296.},{SW*.92,16.,10.});
            }
            // Central animated Tide-water reflecting fountain & landscaped seating court
            const double FW=W*.38, FD=D*.28;
            Detail(Stone,{CX,CY-D*.16,GroundZ+32.},{FW+120.,FD+120.,46.});
            Detail(PoolWater,{CX,CY-D*.16,GroundZ+52.},{FW,FD,12.});
            Detail(Stone,{CX,CY-D*.16,GroundZ+88.},{FW*.22,FD*.22,95.});
            Detail(Ice,{CX,CY-D*.16,GroundZ+140.},{FW*.16,FD*.16,24.});
            for (double BX : {-1.,1.})
            {
                Detail(RoofGrass,{CX+BX*W*.34,CY-D*.16,GroundZ+20.},{W*.18,D*.36,16.});
                Plant(CX+BX*W*.34,CY-D*.16,6.,false);
                Detail(RoofTimber,{CX+BX*(FW*.5+120.),CY-D*.16,GroundZ+44.},{54.,FD*.65,28.});
                Detail(BushBright,{CX+BX*W*.36,CY-D*.30,GroundZ+56.},{180.,155.,92.});
            }
        }
        else if (Theme==2)
        {
            // === THEME 2: LUSH BOTANICAL CITY PARK, GARDEN & POND ===
            Detail(Lawns,{CX,CY,GroundZ+14.},{W*.96,D*.94,12.});
            // Diagonal stone walking paths meeting at a central pavilion pond
            for (int32 Ang : {0, 90})
                Detail(RoofPaver,{CX,CY,GroundZ+22.},{Ang?360.:W*.92,Ang?D*.90:360.,10.});
            // Scenic central garden pond with stone rim & glowing bridge
            const double PW=W*.28, PD=D*.30;
            Detail(Stone,{CX,CY,GroundZ+26.},{PW+95.,PD+95.,24.});
            Detail(PoolWater,{CX,CY,GroundZ+38.},{PW,PD,10.});
            Detail(RoofTimber,{CX,CY,GroundZ+48.},{PW*1.12,260.,18.});
            // Lush tree groves, organic LeafBush hedges & golden wildflower beds
            for (int32 T=0; T<18; ++T)
            {
                const double TX=CX+BlocksRng.FRandRange(-W*.42,W*.42);
                const double TY=CY+BlocksRng.FRandRange(-D*.40,D*.40);
                if (FMath::Abs(TX-CX)<PW*.62 && FMath::Abs(TY-CY)<PD*.62) continue;
                Plant(TX,TY,6.,false);
                if (T%2==0)
                    Detail((T%4?BushBright:BushDark),{TX+210.,TY-140.,GroundZ+52.},{210.,180.,105.});
                if (T%3==0)
                    Detail(WildBloom,{TX-180.,TY+120.,GroundZ+36.},{110.,85.,28.});
            }
            // Park benches & warm globe lamps along main garden path
            for (double S : {-1.,1.})
            {
                Detail(RoofTimber,{CX+S*W*.26,CY+260.,GroundZ+44.},{220.,62.,32.});
                Detail(RoofTimber,{CX+S*W*.26,CY-260.,GroundZ+44.},{220.,62.,32.});
                Detail(Steel,{CX+S*W*.32,CY+240.,GroundZ+180.},{16.,16.,320.});
                Detail(Warm,{CX+S*W*.32,CY+240.,GroundZ+348.},{42.,42.,42.});
            }
        }
        else
        {
            // === THEME 3: CIVIC FOUNTAIN PIAZZA & STREET-FOOD MARKET KIOSKS ===
            // Central geometric fountain plaza
            const double FR=FMath::Min(W,D)*.26;
            Detail(Stone,{CX,CY,GroundZ+30.},{FR*1.45,FR*1.45,42.});
            Detail(PoolWater,{CX,CY,GroundZ+48.},{FR*1.25,FR*1.25,10.});
            Detail(Stone,{CX,CY,GroundZ+92.},{FR*.34,FR*.34,110.});
            Detail(Warm,{CX,CY,GroundZ+154.},{FR*.22,FR*.22,22.});
            // 4 charming street-food / artisan market kiosks framing the piazza corners
            for (double SX : {-1.,1.}) for (double SY : {-1.,1.})
            {
                const double KX=CX+SX*W*.30, KY=CY+SY*D*.28;
                Box({KX,KY,GroundZ+135.},{520.,320.,240.},FLinearColor(.24f,.26f,.30f));
                Detail(Warm,{KX,KY-SY*166.,GroundZ+155.},{440.,16.,65.});
                Detail((SX*SY>0?Clay:Ice),{KX,KY,GroundZ+268.},{600.,400.,26.});
                Detail(RoofTimber,{KX,KY-SY*280.,GroundZ+26.},{420.,180.,14.});
                Plant(CX+SX*W*.42,CY+SY*D*.36,6.,false);
                Detail(BushDark,{CX+SX*W*.18,CY+SY*D*.38,GroundZ+48.},{175.,145.,88.});
            }
        }
    };
    // Keep MetroGrid strictly on paved land EAST of the coastal promenade (-26400) & WEST of East Bank edge (342000) —
    // ZERO buildings on the beach sand or out in the ocean!
    for(int32 Column=0;Column<20;++Column)
    for(int32 Row=-26;Row<26;++Row)
    {
        const double South=MetroGrid::Cross(Row), North=MetroGrid::Cross(Row+1);
        const double MidY=(South+North)*.5;
        const double Left=MetroGrid::Avenue(Column);
        if (Left<-25200. || Left+18000.>342000.) continue;
        if (Column<3 && (Row==-1 || Row==0)) continue;
        if ((Column>=8 && Column<=10) || ZoneSix::Mountains(Left+9000,MidY) ||
            ZoneSix::Runway(Left+9000,MidY)) continue;
        if (ZoneSix::Water(Left+9000,MidY) || ZoneSix::Water(Left+1800,MidY) || ZoneSix::Water(Left+16200,MidY)) continue;
        if (GrandPark::Inside(Left+9000,MidY)) continue;
        // Turn previously EMPTY buffer/civic blocks into vibrant Meals/Cafe Plazas, Shopping Malls, Parks & Gardens!
        const bool EmptyCivic=(Column>=11 && Column<17 && ((Row>=11 && Row<=20) || (Row>=-4 && Row<=4)));
        const bool EmptyMidtown=(Column==7 && Row>=-8 && Row<=0);
        const bool EmptyParkBuf=(Left+9000.<52000. && MidY>22000. && MidY<132000.);
        const bool EmptyRailBuf=(FMath::Abs(MidY-128000.)<5000.);
        if (EmptyCivic || EmptyMidtown || EmptyParkBuf || EmptyRailBuf)
        {
            const int32 Theme=FMath::Abs(Column*3+Row*5)%4;
            BuildLifestylePlaza(Left+9000.,MidY,18000.,North-South,Theme);
            continue;
        }
        for(double CornerX : {Left+801.,Left+17199.})
        for(double CornerY : {South+836.,North-836.})
        {
            Detail(LampPosts,{CornerX,CornerY,-1780},{16,16,480});
            Detail(LampPosts,{CornerX+(CornerX<Left+9000.?-70.:70.),CornerY,-1545},{140,12,12});
            Detail(Globes,{CornerX+(CornerX<Left+9000.?-120.:120.),CornerY,-1535},{64,52,20});
        }
        // Mid-block LED street lights for continuous boulevard illumination.
        for (double SideX : {Left+801., Left+17199.})
        {
            const double ArmDir=(SideX<Left+9000.)?-1.:1.;
            Detail(LampPosts,{SideX,MidY,-1780},{16,16,480});
            Detail(LampPosts,{SideX+ArmDir*65.,MidY,-1545},{130,12,12});
            Detail(Globes,{SideX+ArmDir*115.,MidY,-1535},{60,48,18});
        }
        // Cantilevered intersection traffic-light masts & dark signal housings.
        if (Column<18 && FMath::Abs(Row)<=18)
        {
            for (int32 TS : {-1, 1})
            {
                const double PX = TS>0 ? Left+860. : Left+17140.;
                const double PY = TS>0 ? South+920. : North-920.;
                Detail(LampPosts,{PX,PY,-1730},{20,20,580});
                Detail(LampPosts,{PX-TS*260.,PY,-1455},{520,16,16});
                Detail(Frame,{PX-TS*340.,PY,-1495},{130,36,42});
                Detail(LampPosts,{PX,PY-TS*240.,-1480},{16,480,16});
                Detail(Frame,{PX,PY-TS*320.,-1520},{36,130,42});
            }
        }
        const bool Park=BlocksRng.FRand()<.06f;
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
        // Fewer buildings per block creates wider plazas, green space & stepped entrances off the roads!
        const int32 Bays=Docks?2:3;
        const double PitchCm=15600./Bays;
        for(int32 Bay=0;Bay<Bays;++Bay)
        for(double Side : {-1.,1.})
        {
            const double HalfBlock=(North-South)*.5-1250.;
            const double WidthCm=PitchCm*BlocksRng.FRandRange(0.54f,0.78f);
            const double DepthCm=HalfBlock*BlocksRng.FRandRange(0.54f,0.78f);
            const double Floors=Core?BlocksRng.RandRange(12,62):BlocksRng.RandRange(2,Docks?7:20);
            const double HeightCm=Floors*360.;
            const double JitterX=BlocksRng.FRandRange(-120.f,120.f);
            constexpr double PlinthH=76.;
            const FVector GroundLot(Left+1200+(Bay+.5)*PitchCm+JitterX,MidY+Side*(HalfBlock*.5+120),-2020.);
            const FVector Lot=GroundLot+FVector(0.,0.,PlinthH);
            // Solid elevated stone plaza / podium separating every building cleanly from the asphalt road.
            Detail(SolidRoof,GroundLot+FVector(0.,0.,PlinthH*.5),{WidthCm+360.,DepthCm+340.,PlinthH});
            // Three walkable solid entrance stairs leading UP from the street sidewalk to the raised plaza!
            const double StairY=GroundLot.Y+Side*(DepthCm*.5+170.);
            for (int32 St=0; St<3; ++St)
            {
                const double SH=(3-St)*25.;
                Detail(SolidRoof,{GroundLot.X,StairY+Side*(St*46.+24.),-2020.+SH*.5},{440.,52.,SH});
            }
            // Grand recessed entrance lobby canopy, warm soffit lighting, flanking columns & plaza greenery!
            const double DoorY=Side*(DepthCm*.5+20.);
            Detail(Dark,Lot+FVector(0.,DoorY,165.),{380.,26.,330.});
            Detail(Steel,Lot+FVector(0.,Side*(DepthCm*.5+95.),345.),{480.,185.,24.});
            Detail(Warm,Lot+FVector(0.,Side*(DepthCm*.5+90.),328.),{390.,36.,10.});
            for (double ColS : {-1., 1.})
            {
                Detail(Stone,Lot+FVector(ColS*215.,Side*(DepthCm*.5+155.),165.),{36.,36.,330.});
                // Manicured planter box & leafy shrub flanking the raised stairs
                Detail(Stone,GroundLot+FVector(ColS*360.,Side*(DepthCm*.5+190.),PlinthH+24.),{160.,110.,48.});
                Detail(((Bay+int32(ColS>0))%2?BushDark:BushBright),GroundLot+FVector(ColS*360.,Side*(DepthCm*.5+190.),PlinthH+84.),{140.,120.,92.});
            }
            const int32 StyleIdx=BlocksRng.RandRange(0,7);
            const int32 Arch=BlocksRng.RandRange(0,9);
            auto* BodyPool=TowerPools[StyleIdx];
            auto* TrimPool=TowerPools[(StyleIdx+3)%8];
            // Symmetrical urban zoning: iconic sculptural towers mirror across the riverbanks & core!
            const int32 DistFromRiver=FMath::Abs(Column-9);
            const bool WaterfrontCore=(DistFromRiver<=5 && Row>=-18 && Row<=6);
            const bool SymSlot=(Column%2==0);
            const double SymHeightBias=WaterfrontCore?(1.28-0.06*DistFromRiver):0.85;
            const double SymFloors=FMath::Clamp(Floors*SymHeightBias,3.,72.);
            const double SculptH=SymFloors*360.;
            const int32 SculptPick=(FMath::Abs(Row)+DistFromRiver+Bay)%7;
            // Place monumental Civic Domes symmetrically at major waterfront plazas.
            if (DistFromRiver==2 && (Row==6 || Row==-10 || Row==16) && Bay==1 && Side>0)
            {
                const double DomeDia=FMath::Min(WidthCm,DepthCm)*2.6;
                SculptGlass[7]->AddInstance(FTransform(FRotator::ZeroRotator,Lot,FVector(DomeDia/100.,DomeDia/100.,DomeDia*0.55/100.)),true);
                Detail(Ice,Lot+FVector(0,0,60),{DomeDia*1.04,DomeDia*1.04,28});
                continue;
            }
            if (WaterfrontCore && (Bay==1 || Bay==2 || SymSlot) && SculptGlass[SculptPick]->GetStaticMesh())
            {
                // Use sculptural twisted, sail, Burj-stepped, oval, slanted, diamond & curved towers!
                auto* SP=(FMath::Abs(Row+Bay)%2==0)?SculptGlass[SculptPick]:SculptBay[SculptPick];
                const double Sx=(WidthCm*1.04)/100.;
                const double Sy=(DepthCm*1.04)/100.;
                const double Sz=SculptH/100.;
                const double Yaw=(Column<9?0.:180.)+(Side>0?0.:180.);
                SP->AddInstance(FTransform(FRotator(0,Yaw,0),Lot,FVector(Sx,Sy,Sz)),true);
                // Solid flat landing cap tucked strictly INSIDE sculptural crown footprint (zero overhang).
                const double SculptCapScale=(SculptPick==2)?0.22:((SculptPick==1)?0.30:0.46);
                Detail(SolidRoof,Lot+FVector(0,0,SculptH-20.),{WidthCm*SculptCapScale,DepthCm*SculptCapScale,30.});
                // Crown spire + aviation beacon on tallest landmark towers
                if (SymFloors>34.)
                {
                    Detail(Steel,Lot+FVector(0,0,SculptH+580),{34,34,1160});
                    Detail(Ice,Lot+FVector(0,0,SculptH+1175),{68,68,68});
                }
                // Network / 5G telecom tower on selected sculptural roofs
                else if ((Bay+Row*3+Column)%5==0)
                {
                    Detail(Steel,Lot+FVector(WidthCm*0.18,0,SculptH+420.),{22,22,840.});
                    Detail(Frame,Lot+FVector(WidthCm*0.18,0,SculptH+640.),{140,140,18.});
                    Detail(Light,Lot+FVector(WidthCm*0.18+65.,0,SculptH+650.),{18,52,110.});
                    Detail(Light,Lot+FVector(WidthCm*0.18-65.,0,SculptH+650.),{18,52,110.});
                    Detail(Warm,Lot+FVector(WidthCm*0.18,0,SculptH+855.),{40,40,40.});
                }
                continue;
            }
            // Track EXACT top shaft footprint & center for every Arch type so ZERO roofs ever overhang!
            double TopX=0., TopY=0., TopW=WidthCm, TopD=DepthCm, TopZ=HeightCm;
            bool bCylinderTop=false, bTwinTop=false;
            double TwinSlabW=WidthCm*0.36;
            if (Arch==4 && Floors>=10)
            {
                // Cylindrical glass spire with stepped structural rings.
                const double Dia=FMath::Min(WidthCm,DepthCm)*0.92;
                Detail(CylTowers[StyleIdx%2],Lot+FVector(0,0,HeightCm*.5),{Dia,Dia,HeightCm});
                Detail(CylTowers[(StyleIdx+1)%2],Lot+FVector(0,0,HeightCm+450),{Dia*.62,Dia*.62,900});
                Detail(Steel,Lot+FVector(0,0,HeightCm+20),{Dia+40,Dia+40,42});
                Detail(Steel,Lot+FVector(0,0,HeightCm*0.55),{Dia+36,Dia+36,36});
                Detail(Steel,Lot+FVector(0,0,HeightCm+1450),{46,46,1200});
                Detail(Warm,Lot+FVector(0,0,HeightCm+2070),{72,72,72});
                bCylinderTop=true;
            }
            else if (Arch==6 && Floors>=12)
            {
                // Ziggurat / stepped pyramid landmark tower.
                const double T1=HeightCm*0.46, T2=HeightCm*0.30, T3=HeightCm*0.24;
                Detail(BodyPool,Lot+FVector(0,0,T1*.5),{WidthCm,DepthCm,T1});
                Detail(TrimPool,Lot+FVector(0,0,T1+T2*.5),{WidthCm*0.72,DepthCm*0.72,T2});
                Detail(BodyPool,Lot+FVector(0,0,T1+T2+T3*.5),{WidthCm*0.44,DepthCm*0.44,T3});
                TopW=WidthCm*0.44; TopD=DepthCm*0.44;
            }
            else if (Arch==7 && Floors>=10)
            {
                // Cylindrical rotunda podium + slender needle tower.
                const double PodH=FMath::Min(HeightCm*0.26,1200.);
                const double Dia=FMath::Min(WidthCm,DepthCm)*0.96;
                Detail(CylTowers[(StyleIdx+1)%2],Lot+FVector(0,0,PodH*.5),{Dia,Dia,PodH});
                Detail(BodyPool,Lot+FVector(0,0,PodH+(HeightCm-PodH)*.5),{WidthCm*0.48,DepthCm*0.52,HeightCm-PodH});
                TopW=WidthCm*0.48; TopD=DepthCm*0.52;
            }
            else if (Arch==8 && Floors>=9)
            {
                // Clean stepped double-tier modern office tower with cornice bands.
                const double LowerH=HeightCm*0.56;
                Detail(BodyPool,Lot+FVector(0,0,LowerH*.5),{WidthCm*0.92,DepthCm*0.90,LowerH});
                Detail(Steel,Lot+FVector(0,0,LowerH+18),{WidthCm*0.95,DepthCm*0.93,36});
                Detail(TrimPool,Lot+FVector(0,0,LowerH+(HeightCm-LowerH)*.5),{WidthCm*0.72,DepthCm*0.72,HeightCm-LowerH});
                TopW=WidthCm*0.72; TopD=DepthCm*0.72;
            }
            else if (Arch==9 && Floors>=14)
            {
                // Corporate glass monolith with vertical glowing corner strips.
                Detail(BodyPool,Lot+FVector(0,0,HeightCm*.5),{WidthCm*0.78,DepthCm*0.92,HeightCm});
                for (double SideX : {-1.,1.})
                    Detail(Cool,Lot+FVector(SideX*WidthCm*0.40,0,HeightCm*.52),{18,DepthCm*0.18,HeightCm*0.90});
                TopW=WidthCm*0.78; TopD=DepthCm*0.92;
            }
            else if (Arch==1 && Floors>=12)
            {
                // Twin-slab tower joined by a lit mid-level skybridge (rooftops built per-slab below!).
                for (double Twin : {-1.,1.})
                    Detail(BodyPool,Lot+FVector(Twin*WidthCm*0.26,0,HeightCm*.5),{TwinSlabW,DepthCm*0.88,HeightCm});
                Detail(TrimPool,Lot+FVector(0,0,HeightCm*0.62),{WidthCm*0.58,DepthCm*0.36,340});
                Detail(Ice,Lot+FVector(0,0,HeightCm*0.62-175),{WidthCm*0.58,DepthCm*0.40,28});
                bTwinTop=true;
                TopW=TwinSlabW; TopD=DepthCm*0.88;
            }
            else if (Arch==2 && Floors>=8)
            {
                // Cantilevered modern tower: recessed podium base + wider upper shaft (flush top!).
                const double PodH=FMath::Min(HeightCm*0.30,1400.);
                Detail(TrimPool,Lot+FVector(0,0,PodH*.5),{WidthCm*0.68,DepthCm*0.68,PodH});
                Detail(BodyPool,Lot+FVector(0,0,PodH+(HeightCm-PodH)*.5),{WidthCm,DepthCm,HeightCm-PodH});
                Detail(Brass,Lot+FVector(0,0,PodH+18),{WidthCm+24,DepthCm+24,30});
            }
            else if (Arch==5)
            {
                // Asymmetric L-shaped podium with an offset taller corner tower (flush top aligned to offset!).
                const double PodH=FMath::Min(HeightCm*0.28,1100.);
                Detail(TrimPool,Lot+FVector(0,0,PodH*.5),{WidthCm,DepthCm,PodH});
                const double OffS=(Bay%2?1.:-1.);
                TopX=OffS*WidthCm*0.18; TopY=Side*DepthCm*0.14;
                TopW=WidthCm*0.62; TopD=DepthCm*0.68;
                Detail(BodyPool,Lot+FVector(TopX,TopY,HeightCm*.5),{TopW,TopD,HeightCm});
            }
            else
            {
                // Modern rectangular tower (Arch 0 / 3) crowned with exact-footprint architectural roofs below.
                Detail(BodyPool,Lot+FVector(0,0,HeightCm*.5),{WidthCm,DepthCm,HeightCm});
                if (Arch==0 && Floors>=14)
                {
                    Detail(TrimPool,Lot+FVector(0,0,HeightCm+340),{WidthCm*.72,DepthCm*.68,680});
                    TopW=WidthCm*0.72; TopD=DepthCm*0.68; TopZ=HeightCm+680.;
                }
            }
            if (Floors>42 && !bCylinderTop && !bTwinTop)
            {
                Detail(Steel,Lot+FVector(TopX+TopW*0.30,TopY-TopD*0.28,TopZ+720),{42,42,1440});
                Detail(Warm,Lot+FVector(TopX+TopW*0.30,TopY-TopD*0.28,TopZ+1455),{74,74,74});
            }
            // Build realistic, flush, ZERO-overhang architectural rooftops matching the 5 reference styles!
            auto BuildRealRoof=[&](const FVector& RC, double RW, double RD, int32 RVar, bool bAllowMast)
            {
                const double ParT=FMath::Clamp(FMath::Min(RW,RD)*0.045,32.,58.);
                const double ParH=108.;
                const double IW=FMath::Max(160.,RW-ParT*2.);
                const double ID=FMath::Max(160.,RD-ParT*2.);
                // Recessed solid colliding roof deck strictly INSIDE exact building footprint!
                Detail(RoofPaver,RC+FVector(0,0,10.),{IW+10.,ID+10.,26.});
                if (RVar==0 && Floors>=10)
                {
                    // Style 1: Sculptural curved glass/steel crown shroud wrapping recessed mechanical penthouse
                    const double ShroudH=FMath::Clamp(FMath::Min(RW,RD)*0.56,520.,1180.);
                    const double Yaw=((Column+Row+Bay)%4)*90.;
                    RoofShroudPool->AddInstance(FTransform(FRotator(0,Yaw,0),RC+FVector(0,0,-8.),FVector(RW/100.,RD/100.,ShroudH/100.)),true);
                    Detail(RoofParapet,RC+FVector(0,0,ShroudH*0.22),{IW*0.50,ID*0.44,ShroudH*0.40});
                    Detail(Steel,RC+FVector(-IW*0.20,ID*0.18,ShroudH*0.14),{IW*0.22,ID*0.18,ShroudH*0.20});
                    Detail(Dark,RC+FVector(0,0,ShroudH*0.42+6.),{IW*0.46,ID*0.40,12.});
                }
                else if (RVar==1 && Floors>=12)
                {
                    // Style 2: Open champagne-white finned arch crown + helipad + green border + side infinity pool!
                    const double CrownH=FMath::Clamp(FMath::Min(RW,RD)*0.52,480.,980.);
                    const double Yaw=((Column+Bay)%2)*90.;
                    RoofArchPool->AddInstance(FTransform(FRotator(0,Yaw,0),RC+FVector(0,0,-8.),FVector(RW/100.,RD/100.,CrownH/100.)),true);
                    // Green planter borders around the helipad court
                    Detail(RoofGrass,RC+FVector(0,-ID*0.36,28.),{IW*0.86,ID*0.18,16.});
                    Detail(RoofGrass,RC+FVector(0,ID*0.36,28.),{IW*0.86,ID*0.18,16.});
                    if (IW>=600. && ID>=600.)
                        for (double SX : {-0.30,0.,0.30})
                            Detail(BushBright,RC+FVector(SX*IW,ID*0.36,68.),{135.,110.,82.});
                    // Bold recessed Helipad "H" + 4 corner amber beacons
                    const double PadSz=FMath::Min(IW,ID)*0.56;
                    Detail(SolidRoof,RC+FVector(-IW*0.10,0,26.),{PadSz,PadSz,16.});
                    Detail(Light,RC+FVector(-IW*0.10-PadSz*0.17,0,36.),{24.,PadSz*0.48,6.});
                    Detail(Light,RC+FVector(-IW*0.10+PadSz*0.17,0,36.),{24.,PadSz*0.48,6.});
                    Detail(Light,RC+FVector(-IW*0.10,0,36.),{PadSz*0.34,24.,6.});
                    for (double CX : {-1.,1.}) for (double CY : {-1.,1.})
                        Detail(Warm,RC+FVector(-IW*0.10+CX*PadSz*0.42,CY*PadSz*0.42,38.),{26.,26.,16.});
                    // Sleek side infinity pool + white penthouse core box
                    Detail(PoolWater,RC+FVector(IW*0.32,0,30.),{IW*0.22,ID*0.54,10.});
                    Detail(RoofParapet,RC+FVector(-IW*0.10,-ID*0.32,126.),{IW*0.34,ID*0.22,205.});
                }
                else if (RVar==2)
                {
                    // Style 3: Luxury landscaped rooftop terrace with timber deck, glass pergola, pool & garden shrubs!
                    for (double PS : {-1.,1.})
                    {
                        Detail(RoofParapet,RC+FVector(PS*(RW*.5-ParT*.5),0,ParH*.5),{ParT,RD,ParH});
                        Detail(RoofParapet,RC+FVector(0,PS*(RD*.5-ParT*.5),ParH*.5),{IW,ParT,ParH});
                        // Dark architectural safety rail on top of white parapet
                        Detail(Frame,RC+FVector(PS*(RW*.5-ParT*.5),0,ParH+24.),{14.,RD,42.});
                        Detail(Frame,RC+FVector(0,PS*(RD*.5-ParT*.5),ParH+24.),{RW,14.,42.});
                    }
                    // Manicured green perimeter garden planters + multi-lobed LeafBush shrubs
                    Detail(RoofGrass,RC+FVector(-IW*0.35,0,28.),{IW*0.20,ID*0.86,18.});
                    Detail(RoofGrass,RC+FVector(0,-ID*0.36,28.),{IW*0.86,ID*0.18,18.});
                    if (IW>=550.)
                    {
                        for (double BY : {-0.30,0.,0.30})
                            Detail((BY==0.?BushDark:BushBright),RC+FVector(-IW*0.35,BY*ID,70.),{135.,118.,88.});
                    }
                    // Elevated warm teak timber deck + black-framed glass-roofed pergola pavilion + lounge seating
                    Detail(RoofTimber,RC+FVector(IW*0.16,ID*0.16,28.),{IW*0.50,ID*0.48,18.});
                    for (double PX : {-1.,1.}) for (double PY : {-1.,1.})
                        Detail(Frame,RC+FVector(IW*0.16+PX*(IW*0.21),ID*0.16+PY*(ID*0.20),142.),{18.,18.,215.});
                    Detail(Frame,RC+FVector(IW*0.16,ID*0.16,252.),{IW*0.46,ID*0.44,16.});
                    Detail(Dark,RC+FVector(IW*0.16,ID*0.16,258.),{IW*0.40,ID*0.38,8.});
                    Detail(Warm,RC+FVector(IW*0.16,ID*0.16,238.),{IW*0.28,22.,10.});
                    Detail(RoofParapet,RC+FVector(IW*0.16,ID*0.16,62.),{IW*0.24,ID*0.14,48.});
                    // Sleek dark-stone reflecting / infinity pool with animated Tide water + warm strip light
                    const double PW=IW*0.32, PD=ID*0.40;
                    Detail(Stone,RC+FVector(IW*0.16,-ID*0.22,28.),{PW+56.,PD+56.,16.});
                    Detail(PoolWater,RC+FVector(IW*0.16,-ID*0.22,38.),{PW,PD,8.});
                    Detail(Warm,RC+FVector(IW*0.16,-ID*0.22+PD*0.5+14.,40.),{PW*0.8,14.,8.});
                    // White modern rooftop access penthouse cabin with floor-to-ceiling glass door
                    Detail(RoofParapet,RC+FVector(-IW*0.14,ID*0.22,126.),{IW*0.34,ID*0.30,210.});
                    Detail(Dark,RC+FVector(-IW*0.14+IW*0.17,ID*0.22,120.),{14.,ID*0.22,175.});
                    Detail(Frame,RC+FVector(-IW*0.14,ID*0.22,235.),{IW*0.36,ID*0.32,14.});
                }
                else
                {
                    // Style 4: Clean recessed parapet mechanical roof with fine skylight louver grid (ref image 4!)
                    for (double PS : {-1.,1.})
                    {
                        Detail(RoofParapet,RC+FVector(PS*(RW*.5-ParT*.5),0,ParH*.5),{ParT,RD,ParH});
                        Detail(RoofParapet,RC+FVector(0,PS*(RD*.5-ParT*.5),ParH*.5),{IW,ParT,ParH});
                        Detail(Steel,RC+FVector(PS*(RW*.5-ParT*.5),0,ParH+8.),{ParT+10.,RD+4.,12.});
                        Detail(Steel,RC+FVector(0,PS*(RD*.5-ParT*.5),ParH+8.),{RW+4.,ParT+10.,12.});
                    }
                    // Crisp recessed skylight / concrete grid panels
                    const int32 GCount=5;
                    for (int32 gi=0; gi<=GCount; ++gi)
                    {
                        const double gx=-IW*0.42+gi*(IW*0.84/GCount);
                        const double gy=-ID*0.42+gi*(ID*0.84/GCount);
                        Detail(Steel,RC+FVector(gx,0,26.),{10.,ID*0.86,10.});
                        Detail(Steel,RC+FVector(0,gy,26.),{IW*0.86,10.,10.});
                    }
                    // Neat mechanical penthouse + HVAC chiller bank
                    Detail(RoofParapet,RC+FVector(IW*0.22,ID*0.20,108.),{IW*0.30,ID*0.28,175.});
                    Detail(Steel,RC+FVector(-IW*0.22,-ID*0.20,62.),{IW*0.22,ID*0.20,86.});
                    Detail(Dark,RC+FVector(-IW*0.22,-ID*0.20,108.),{IW*0.18,ID*0.16,8.});
                    if (RVar==4 && Floors>=8)
                    {
                        // Optional clean infinity lap pool in the open half of the grid deck
                        Detail(Stone,RC+FVector(-IW*0.14,ID*0.16,28.),{IW*0.38+48.,ID*0.26+48.,16.});
                        Detail(PoolWater,RC+FVector(-IW*0.14,ID*0.16,38.),{IW*0.38,ID*0.26,8.});
                    }
                }
                // Optional sleek 5G / telecom network mast tucked inside one corner of the parapet!
                if (bAllowMast && Floors>=10 && RVar!=0)
                {
                    const double MX=IW*0.34, MY=-ID*0.32;
                    Detail(Steel,RC+FVector(MX,MY,420.),{20,20,820.});
                    Detail(Frame,RC+FVector(MX,MY,620.),{120,120,16.});
                    for (double ASide : {-1.,1.})
                    {
                        Detail(Light,RC+FVector(MX+ASide*54.,MY,628.),{14,42,96.});
                        Detail(Light,RC+FVector(MX,MY+ASide*54.,628.),{42,14,96.});
                    }
                    Detail(Warm,RC+FVector(MX,MY,838.),{36,36,36.});
                }
            };
            const int32 RoofFeat=FMath::Abs(Column*7+Row*13+Bay*3+int32(Side>0?1:0));
            if (bTwinTop)
            {
                // Twin-slab tower: left slab gets luxury pool/garden terrace, right slab gets recessed grid roof!
                BuildRealRoof(Lot+FVector(-WidthCm*0.26,0,TopZ),TwinSlabW,DepthCm*0.88,2,false);
                BuildRealRoof(Lot+FVector(WidthCm*0.26,0,TopZ),TwinSlabW,DepthCm*0.88,4,RoofFeat%4==0);
            }
            else if (!bCylinderTop)
            {
                const int32 RVar=(Floors>=20 && RoofFeat%5==0)?0:((Floors>=16 && RoofFeat%5==1)?1:((RoofFeat%5==2)?2:((RoofFeat%5==3)?3:4)));
                BuildRealRoof(Lot+FVector(TopX,TopY,TopZ),TopW,TopD,RVar,RoofFeat%6==0);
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
    // Warm golden-hour coastal sunlight & true volumetric fog depth (Los Santos daylight!).
    KeySun->SetWorldRotation(bStorm?FRotator(-7,155,0):FRotator(-38,-126,0));
    KeySun->SetIntensity(bStorm?4.8f:11.4f);
    KeySun->SetLightColor(bStorm?FLinearColor(.58f,1.f,.86f):FLinearColor(1.f,.86f,.64f));
    KeySun->SetLightSourceAngle(bStorm?.54f:1.25f);
    SkyBounce->SetWorldRotation(bStorm?FRotator(-25,-55,0):FRotator(-26,54,0));
    SkyBounce->SetLightColor(bStorm?FLinearColor(.49f,.68f,1.f):FLinearColor(.46f,.72f,1.f));
    SkyBounce->SetIntensity(bStorm?2.8f:2.4f);
    Haze->SetFogDensity(bStorm?.045f:.011f);
    Haze->SetFogHeightFalloff(bStorm?.2f:.085f);
    Haze->SetFogMaxOpacity(bStorm?1.f:.68f);
    Haze->SetFogInscatteringColor(bStorm?FLinearColor(.038f,.095f,.11f):FLinearColor(.62f,.76f,.88f));
    Haze->SetStartDistance(bStorm?4000.f:2200.f);
    Haze->SetVolumetricFog(!bStorm);
    if (!bStorm)
    {
        Haze->SetVolumetricFogScatteringDistribution(.62f);
        Haze->SetVolumetricFogAlbedo(FColor(238,224,202));
        Haze->SetVolumetricFogExtinctionScale(.65f);
        Haze->SetVolumetricFogDistance(18000.f);
    }
    // Beyond the play area the painted horizon already contains its haze.
    Haze->SetFogCutoffDistance(bStorm?0.f:320000.f);
    StreetSky->SetLightColor(bStorm?FLinearColor::White:FLinearColor(.84f,.89f,1.f));
    StreetSky->SetLowerHemisphereColor(bStorm?FLinearColor::Black:FLinearColor(.08f,.11f,.16f));
    StreetSky->SetIntensity(bStorm?1.6f:.92f);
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
    if (ResetNow || GetActorLocation().Z < SeaLevel-2500.)
    {
        ResetPilot();
        return;
    }
    // Natural buoyant swimming on all water bodies (harbour channel, river & open ocean).
    const FVector PrePos=GetActorLocation();
    const bool OnBeachPeninsula=(PrePos.X<=-26400. && PrePos.X>=-52000. && PrePos.Y>=-248000. && PrePos.Y<=204000.);
    const bool InWaterZone=!OnBeachPeninsula && (ZoneSix::Water(PrePos.X,PrePos.Y) || (PrePos.X>5000. && PrePos.X<9000. && FMath::Abs(PrePos.Y)<14000.) || PrePos.X<-26400.);
    if (InWaterZone && (!Move->IsFlying() || bSwimming) && PrePos.Z < SeaLevel+48.)
    {
        bSwimming=true;
        const float WaveBob=4.f*FMath::Sin(GetWorld()->GetTimeSeconds()*2.4f+float(PrePos.X*.004));
        const double SurfaceZ=SeaLevel-18.+WaveBob;
        if (PrePos.Z<SurfaceZ)
            SetActorLocation(FVector(PrePos.X,PrePos.Y,FMath::FInterpTo(PrePos.Z,SurfaceZ,Dt,6.f)),false,nullptr,ETeleportType::TeleportPhysics);
        Move->SetMovementMode(MOVE_Flying);
        Move->Velocity.Z=0.;
        if (JumpNow)
        {
            Move->SetMovementMode(MOVE_Falling);
            Move->Velocity.Z=680.;
            bSwimming=false;
        }
    }
    else if (bSwimming && (PrePos.Z>SeaLevel+62. || !InWaterZone))
    {
        bSwimming=false;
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
    if (bSwimming)
    {
        Move->MaxFlySpeed = Boost ? 620 : 340;
        if (Toggle)
        {
            bSwimming=false;
            Move->Velocity.Z=720;
        }
        else if (JumpNow)
        {
            bSwimming=false;
            Move->SetMovementMode(MOVE_Falling);
            Move->Velocity.Z=680.;
        }
    }
    else
    {
        Move->MaxWalkSpeed = Boost ? 900 : 480;
        Move->MaxFlySpeed = Boost ? 3300 : 1500;
    }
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
        East<-26400 && East>-54000?TEXT("West Coast Beach"):TEXT("Midtown");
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
        // Cartoon Sobel ink outlines disabled for photorealistic GTA 5 PBR look.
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
