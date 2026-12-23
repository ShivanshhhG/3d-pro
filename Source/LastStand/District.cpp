#include "MetroGrid.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Harbor.h"
#include "StreetMesh.h"
#include "ProceduralMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
enum EStreetPart { Asphalt, Ivory, Ochre, Cherry, Denim, Rubber, Skin, Coat, Pearl, Tail, Silk, ShellBlack, Pulse, CarStart, WalkerStart=CarStart+4, SleeveStart=WalkerStart+4, ArmStart=SleeveStart+4, JeansPart=ArmStart+4, ShinPart, ShoePart, BikeStart, RainPart=BikeStart+3, PetalPart, AmberPart, BannerPart, HemPart, CoreFX, FireFX, RimPart, CountParts };
constexpr double Streets[]={-3000.,3000.,15000.};
constexpr double Road=-2020.;
constexpr int32 Spokes=16;
FVector WebCenter(int32 Index)
{
    const double Side=Index%2 ? -1 : 1;
    return FVector(1400.+(Index/2)*2000.,Side*(1170+160*(Index%3)),480.+(Index*727)%2350);
}

FTransform Segment(FVector A,FVector B,double Thickness)
{
    return FTransform((B-A).Rotation(),(A+B)*.5,FVector((A-B).Size(),Thickness,Thickness)*.01);
}
}

void AHarborPilot::BuildDistrict(AActor* Host)
{
    auto* Lamp=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CityGlow.CityGlow"));
    auto* Alloy=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CityMetal.CityMetal"));
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Ball=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Tube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* CityTint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CityTint.CityTint"));
    auto Pool=[&](UStaticMesh* Mesh,FLinearColor Tint,UMaterialInterface* Finish)
    {
        auto* Parts=NewObject<UInstancedStaticMeshComponent>(Host);
        Parts->SetMobility(EComponentMobility::Movable);
        Parts->SetStaticMesh(Mesh);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts->SetCanEverAffectNavigation(false);
        Parts->SetCastShadow(Finish!=Lamp);
        if (Finish==Lamp) Parts->SetReceivesDecals(false);
        Parts->RegisterComponent();
        if (Finish || CityTint) Parts->SetMaterial(0,Finish?Finish:CityTint);
        if (auto* Paint=Parts->CreateDynamicMaterialInstance(0))
            Paint->SetVectorParameterValue(TEXT("Color"),Tint);
        return Parts;
    };
    const FLinearColor Colors[]={
        {.012f,.025f,.04f},{.8f,.83f,.88f},{1.f,.43f,.025f},{.65f,.02f,.03f},{.04f,.16f,.28f},
        {.011f,.014f,.018f},{.65f,.32f,.18f},{.14f,.24f,.35f},{4.f,3.6f,2.4f},{3.f,.015f,.006f},
        {.31f,.49f,.55f},{.016f,.012f,.03f},{.04f,2.2f,1.1f}};
    static_assert(UE_ARRAY_COUNT(Colors)==CarStart);
    for(int32 I=0;I<CarStart;++I)
        StreetParts.Emplace(Pool(I==Rubber?Tube:(I==Skin||I==Coat||I==ShellBlack?Ball:Cube),
            Colors[I],I==Pearl||I==Tail||I==Pulse?Lamp:Alloy));
    auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CrowdPaint.CrowdPaint"));
    auto* Lacquer=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Lacquer.Lacquer"));
    TArray<UStaticMesh*> Models;
    for (const TCHAR* Prefix : {TEXT("Motor"),TEXT("Walker"),TEXT("Sleeve"),TEXT("Arm")})
        for (int32 J=0;J<4;++J)
            Models.Add(ReadStreetMesh(FString::Printf(TEXT("%s%d"),Prefix,J),Paint));
    Models.Add(ReadStreetMesh(TEXT("Jeans"),Paint));
    Models.Add(ReadStreetMesh(TEXT("Shin"),Paint));
    Models.Add(ReadStreetMesh(TEXT("Shoes"),Paint));
    for (int32 K=0;K<3;++K)
        Models.Add(ReadStreetMesh(FString::Printf(TEXT("Cycle%d"),K),Paint));
    bDetailedTraffic=!Models.Contains(nullptr);
    UE_LOG(LogTemp,Display,TEXT("District custom meshes active: %d"),int32(bDetailedTraffic));
    for (auto* Model:Models)
    {
        auto* Part=Pool(Model?Model:Cube,FLinearColor::White,nullptr);
        if (Model) Part->SetMaterial(0,StreetParts.Num()<WalkerStart && Lacquer?Lacquer:Paint);
        StreetParts.Emplace(Part);
    }
    StreetParts.Emplace(Pool(Cube,{.22f,.32f,.39f},Lamp));
    StreetParts.Emplace(Pool(Ball,{1.46f,.44f,.58f},Lamp));
    StreetParts.Emplace(Pool(Ball,{3.1f,1.17f,.34f},Lamp));
    StreetParts.Emplace(Pool(Cube,{.015f,.26f,.32f},nullptr));
    StreetParts.Emplace(Pool(Cube,{.96f,.58f,.13f},Alloy));
    StreetParts.Emplace(Pool(Ball,{16.f,7.f,2.f},Lamp));
    StreetParts.Emplace(Pool(Ball,{9.f,.48f,.03f},Lamp));
    auto* RimMesh=ReadStreetMesh(TEXT("RoadWheel"),Paint);
    StreetParts.Emplace(Pool(RimMesh?RimMesh:Tube,FLinearColor::White,RimMesh?Paint:Alloy));
    for (int32 I=0;I<6;++I)
    {
        auto* BeamLamp=NewObject<USpotLightComponent>(Host);
        BeamLamp->SetMobility(EComponentMobility::Movable);
        BeamLamp->SetCastShadows(false);
        BeamLamp->SetAttenuationRadius(1510.f);
        BeamLamp->SetInnerConeAngle(12.f);
        BeamLamp->SetOuterConeAngle(29.f);
        BeamLamp->SetLightColor(FLinearColor(.73f,.86f,1.f));
        BeamLamp->SetIntensity(4200.f);
        BeamLamp->SetVisibility(false);
        BeamLamp->RegisterComponent();
        RoadLights.Emplace(BeamLamp);
    }
    auto* Web=Pool(Cube,{.46f,.66f,.72f},Lamp);
    auto* Curb=Pool(Cube,{.29f,.32f,.34f},nullptr);
    auto* Stripe=Pool(Cube,{.89f,.81f,.59f},nullptr);
    auto* Light=Pool(Cube,{2.2f,1.32f,.54f},Lamp);
    auto Add=[](UInstancedStaticMeshComponent* Group,FVector P,FVector Size)
    { Group->AddInstance(FTransform(FQuat::Identity,P,Size*.01),true); };
    for(double X : Streets)
    {
        for(double S : {-1.,1.})
        {
            Add(Curb,{X+S*882,0,Road+5},{324,27700,10});
            Add(Stripe,{X+S*706,0,Road+2},{7,27600,2});
            for(int32 J=-6;J<=6;++J)
            {
                const FVector Base(X+S*746,J*2100.,Road);
                Add(Curb,Base+FVector(0,0,220),{8,8,440});
                Add(Light,Base+FVector(-S*40,0,442),{90,18,7});
                for(int32 Z=0;Z<4;++Z)
                    Add(Stripe,Base+FVector(-S*386,530.*Z,2),{9,178,2});
            }
        }
    }
    // Late afternoon arcade. One shared quad batch for all the painted window bays.
    auto* Artwork=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/WindowArt.WindowArt"));
    TArray<FVector> WindowVertices;
    TArray<FVector2D> WindowUV;
    TArray<int32> WindowIndices;
    auto Window=[&](FVector P,double Side,int32 Tile)
    {
        const int32 First=WindowVertices.Num();
        for (int32 Corner=0;Corner<4;++Corner)
        {
            const bool Right=Corner==1 || Corner==2;
            const bool Bottom=Corner>=2;
            WindowVertices.Add(P+FVector(0,Side*(Right?95.:-95.),Bottom?-95.:95.));
            WindowUV.Emplace((Tile%2)*.5+(Right?.496:.004),(Tile/2)*.5+(Bottom?.496:.004));
        }
        WindowIndices.Append({First,First+1,First+2,First,First+2,First+3});
    };
    auto* Cream=Pool(Cube,{.96f,.77f,.51f},nullptr);
    auto* BrassTrim=Pool(Cube,{.52f,.32f,.16f},Alloy);
    auto* Cedar=Pool(Cube,{.28f,.075f,.032f},nullptr);
    auto* Edge=Pool(Cube,{.07f,.115f,.17f},nullptr);
    auto* Lantern=Pool(Ball,{3.6f,1.53f,.43f},Lamp);
    UInstancedStaticMeshComponent* Cloth[]={
        Pool(Cube,{.76f,.05f,.075f},nullptr),Pool(Cube,{.018f,.43f,.32f},nullptr),
        Pool(Cube,{.9f,.31f,.024f},nullptr),Pool(Cube,{.29f,.085f,.62f},nullptr)};
    auto* TreeA=ReadStreetMesh(TEXT("Blossom"),Paint);
    auto* TreeB=ReadStreetMesh(TEXT("Maple"),Paint);
    auto* Pink=Pool(TreeA?TreeA:Ball,{.98f,.28f,.49f},nullptr);
    auto* Green=Pool(TreeB?TreeB:Ball,{.19f,.56f,.29f},nullptr);
    auto* Leaves=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/MarketLeaves.MarketLeaves"));
    if (TreeA) Pink->SetMaterial(0,Leaves?Leaves:Paint);
    if (TreeB) Green->SetMaterial(0,Leaves?Leaves:Paint);
    auto* Pavestone=Pool(Cube,{.52f,.49f,.44f},nullptr);
    if (auto* Stone=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/HarborRain.HarborRain")))
        Pavestone->SetMaterial(0,Stone);
    auto* Ivy=Pool(Ball,{.035f,.26f,.135f},nullptr);
    auto* Lime=Pool(Ball,{.29f,.62f,.115f},nullptr);
    auto* Flowers=Pool(Ball,{1.f,.22f,.37f},nullptr);
    FRandomStream Garden(441);
    for(double X : Streets)
    {
        for(int32 Row=-5;Row<=5;Row+=2)
        {
            auto Tie=[&](int32 K)
            {
                return FVector(X+K*174.,Row*2100.+420,Road+626+3.6*K*K);
            };
            for(int32 K=-6;K<6;++K)
                Edge->AddInstance(Segment(Tie(K),Tie(K+1),3),true);
            for(int32 K=-5;K<=5;++K)
            {
                const FVector Anchor=Tie(K);
                Add(BrassTrim,Anchor-FVector(0,0,10),{2,2,22});
                Add(Cedar,Anchor-FVector(0,0,22),{23,23,5});
            }
        }
        for (int32 J=-5;J<=5;J+=2)
            for(int32 Bar=-12;Bar<=12;++Bar)
                Add(Stripe,{X+Bar*58.,J*2100.+1050,Road+3},{32,277,2});
        for(double S : {-1.,1.})
        {
            for(int32 Step=-115;Step<=115;++Step)
                Add(Pavestone,{X+S*882,Step*119.,Road+10},{324,118,3});
            for(int32 J=-6;J<6;++J)
            {
                const FVector P(X+S*985,J*2100.+810,Road+10);
                Add(Cedar,P+FVector(0,0,18),{86,151,36});
                Add(Cream,P+FVector(0,0,37),{94,160,8});
                Add(Edge,P+FVector(0,0,42),{82,148,3});
                const bool IsPink=(J%3!=0);
                const double Scale=Garden.FRandRange(.85f,1.16f);
                if (IsPink?TreeA:TreeB)
                    (IsPink?Pink:Green)->AddInstance(FTransform(FRotator(0,Garden.FRandRange(-180,180),0),
                        P+FVector(0,0,41),FVector(Scale)),true);
                else
                {
                    Add(Cedar,P+FVector(0,0,141),{22,22,211});
                    Add(IsPink?Pink:Green,P+FVector(0,0,305),{290,298,240});
                }
                // Slatted bench facing the street in the pocket between buildings.
                const FVector Seat=P+FVector(S*57,300,0);
                for(int32 Rail=0;Rail<4;++Rail)
                    Add(Cedar,Seat+FVector(S*Rail*13,0,46),{11,180,6});
                for(double End : {-1.,1.})
                    Add(Edge,Seat+FVector(S*18,End*66,24),{40,8,44});
                Add(Cedar,Seat+FVector(S*41,0,69),{6,180,37});
            }
        }
    }
    // Street-facing glazing, door frames, fabric canopies and illuminated fascias.
    UInstancedStaticMeshComponent* Neon[] = { Pool(Cube,{.03f,1.7f,1.5f},Lamp),Pool(Cube,{2.5f,.18f,.46f},Lamp),
        Pool(Cube,{2.2f,.93f,.12f},Lamp),Pool(Cube,{.36f,.41f,2.2f},Lamp) };
    auto* Shade=Pool(Cube,{.022f,.035f,.063f},Alloy);
    auto* Display=Pool(Cube,{.14f,.22f,.25f},Lamp);
    const TCHAR* Names[]={TEXT("BAY BAKERY"),TEXT("PETAL HOUSE"),TEXT("NORTH BOOKS"),TEXT("LUNAR LAB"),
        TEXT("EMBER CAKES"),TEXT("FERN & IVY"),TEXT("ATLAS BOOKS"),TEXT("HALO ELIXIRS")};
    for(double X : Streets)
    for(double S : {-1.,1.})
    for(int32 J=-6;J<=6;++J)
    {
        if (!J) continue;
        const int32 Index=(J+12+int32(X/2000.)+(S>0?2:0)+8)%8;
        const FVector Wall(X+S*1045,J*2100.,Road);
        auto Trim=[&](UInstancedStaticMeshComponent* Group,double Inset,double Y,double Z,FVector Size)
        { Add(Group,Wall+FVector(-S*Inset,Y,Z),Size); };
        Trim(Display,18,0,158,{9,1110,270});
        Trim(Shade,22,0,371,{42,1140,78});
        Trim(Neon[Index%4],47,0,353,{9,1134,5});

        for(int32 Bay=-4; Bay<=4; ++Bay)
            Trim(BrassTrim,28,Bay*133,144,{12,9,262});
        for(double Side : {-1.,1.})
        {
            Trim(Shade,26,Side*66,141,{8,120,243});
            Trim(Light,31,Side*20,126,{6,4,46});
            Trim(Shade,30,Side*333,55,{14,384,66});
            Trim(Light,30,Side*342,234,{14,376,8});
            Trim(Neon[Index%4],33,Side*486,161,{10,31,88});
        }
        const int32 Style=Index%4;
        // A recessed gallery behind three limestone arches.
        Trim(Edge,20,0,623,{28,1130,380});
        for(int32 Bay=-1; Bay<=1; ++Bay)
        {
            const double Y=Bay*370.;
            Window(Wall+FVector(-S*39,Y,585),S,(Style+1)%4);
            for(double Offset : {-102.,102.})
                Trim(Cloth[Style],42,Y+Offset,585,{11,20,202});
            auto ArcPoint=[&](double A)
            {
                return Wall+FVector(-S*54,Y+185*FMath::Cos(A),630+165*FMath::Sin(A));
            };
            for(int32 Slice=0; Slice<12; ++Slice)
                Cream->AddInstance(Segment(ArcPoint(Slice*PI/12.),ArcPoint((Slice+1)*PI/12.),24),true);
            Trim(BrassTrim,67,Y,788,{11,31,44});
        }
        for(int32 Post=0; Post<4; ++Post)
        {
            const double Y=Post*370.-555;
            Trim(Cream,54,Y,535,{32,31,198});
            Trim(Cream,54,Y,630,{47,51,20});
            Trim(BrassTrim,54,Y,615,{38,38,9});
        }
        Trim(Cream,70,0,445,{141,1150,23});
        Trim(Edge,130,0,500,{8,1140,8});
        Trim(BrassTrim,130,0,549,{11,1140,10});
        for(int32 Rail=-16; Rail<=16; ++Rail)
            Trim(Edge,130,Rail*35.,500,{5,5,94});
        for(double End : {-1.,1.})
        {
            Trim(Cedar,135,End*369,469,{49,245,48});
            for(int32 Sprig=-4; Sprig<=4; ++Sprig)
            {
                const double Y=End*369+Sprig*27.;
                const double Drop=Garden.FRandRange(24.f,112.f);
                Add(Ivy,Wall+FVector(-S*163,Y,505-Drop*.5),{39,39,Drop});
                Add(Lime,Wall+FVector(-S*148,Y,503),{51,43,39});
                Add(Flowers,Wall+FVector(-S*171,Y,514+Garden.FRandRange(-9.f,9.f)),{19,21,17});
            }
        }
        Trim(BrassTrim,149,551,412,{200,8,9});
        // Pitch each canvas band down to the scalloped edge.
        for(int32 Band=-11;Band<=11;++Band)
        {
            auto* Fabric=Band%2?Cloth[Style]:Cream;
            const double Y=Band*49.;
            Fabric->AddInstance(FTransform(FRotator(S*13,0,0),Wall+FVector(-S*83,Y,302),
                FVector(1.42,.49,.065)),true);
            Trim(Fabric,152,Y,278,{6,49,18});
        }
        for(double End : {-1.,1.})
        {
            for(double Center : {233.,433.})
            {
                Trim(Cedar,39,End*Center,142,{14,201,205});
                Window(Wall+FVector(-S*49,End*Center,142),S,Style);
                Trim(BrassTrim,51,End*Center,45,{17,201,8});
            }
            Trim(Edge,78,End*116,230,{4,4,81});
            Add(Lantern,Wall+FVector(-S*78,End*116,205),{33,33,52});
            Trim(BrassTrim,78,End*116,231,{25,25,7});
            Trim(Cream,42,End*548,156,{48,32,287});
        }
        auto* Sign=NewObject<UTextRenderComponent>(Host);
        Sign->SetText(FText::FromString(Names[Index]));
        Sign->SetWorldSize(47.f);
        Sign->SetHorizontalAlignment(EHTA_Center);
        Sign->SetVerticalAlignment(EVRTA_TextCenter);
        Sign->SetWorldLocationAndRotation(Wall+FVector(-S*47,0,374),FRotator(0,S>0?180:0,0));
        Sign->SetCastShadow(false);
        Sign->RegisterComponent();
        if (X==3000 && FMath::Abs(J)<=3)
        {
            auto* Bulb=NewObject<UPointLightComponent>(Host);
            Bulb->SetMobility(EComponentMobility::Movable);
            Bulb->SetWorldLocation(Wall+FVector(-S*133,0,240));
            Bulb->SetLightColor(Index%2?FLinearColor(1,.43f,.16f):FLinearColor(1,.69f,.32f));
            Bulb->SetIntensity(1250);
            Bulb->SetAttenuationRadius(610);
            Bulb->SetCastShadows(false);
            Bulb->RegisterComponent();
        }
    }
    if (Artwork)
    {
        auto* Panes=NewObject<UProceduralMeshComponent>(Host);
        Panes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Panes->SetCastShadow(false);
        Panes->RegisterComponent();
        Panes->CreateMeshSection_LinearColor(0,WindowVertices,WindowIndices,TArray<FVector>(),WindowUV,
            TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
        Panes->SetMaterial(0,Artwork);
    }
    // Sagging capture spirals on radial frames, anchored to neighbouring towers.
    for(int32 I=0;I<20;++I)
    {
        const FVector Hub=WebCenter(I);
        auto Node=[&](int32 J,double Radius)
        {
            const double A=J*2.*PI/Spokes;
            return Hub+FVector(110*Radius*Radius,760*FMath::Cos(A)*Radius,
                (790*FMath::Sin(A)+75*FMath::Sin(3*A+I))*Radius);
        };
        for(int32 J=0;J<Spokes;++J)
        {
            Web->AddInstance(Segment(Hub,Node(J,1.12),3.6),true);
            for(int32 L=1;L<=6;++L)
            {
                const FVector A=Node(J,L*.15), B=Node(J+1,L*.15);
                const FVector Mid=Hub+((A+B)*.5-Hub)*.925;
                Web->AddInstance(Segment(A,Mid,2.4),true);
                Web->AddInstance(Segment(Mid,B,2.4),true);
            }
            if (J%4==0)
            {
                const FVector Tip=Node(J,1.12);
                Web->AddInstance(Segment(Tip,Tip+FVector(520,Hub.Y>0?880.:-880.,J==4?720.:-480.),5),true);
            }
        }
    }
    AnimateDistrict(.04f);
}

void AHarborPilot::AnimateDistrict(float Dt)
{
    StreetClock+=Dt;
    StreetStep+=Dt;
    if (StreetParts.Num()!=CountParts || StreetStep<.016f) return;
    const double Elapsed=StreetStep;
    StreetStep=0;
    const FVector Focus=GetActorLocation();
    constexpr int32 Legacy=UE_ARRAY_COUNT(Streets);
    constexpr int32 Routes=Legacy+3+5;
    Crowd.SetNum(Legacy*80+(Routes-Legacy)*40);
    int32 Slot=0;
    const double T=StreetClock;
    TArray<FTransform> Frames[CountParts];
    for(int32 Route=0;Route<Routes;++Route)
    for(double Sign : {-1.,1.})
    {
        const bool LocalRoute=Route<Legacy;
        const bool AcrossTown=Route>=Legacy+3;
        const double CrossIndex=FMath::Sign(Focus.Y)*FMath::Max(0.,(FMath::Abs(Focus.Y)-6000.)/9000.);
        const int32 GridId=AcrossTown?MetroGrid::Nearest(Route-Legacy-3,5,CrossIndex):
            MetroGrid::Nearest(Route-Legacy,3,(Focus.X-MetroGrid::West)/MetroGrid::Block);
        const double X=LocalRoute?Streets[Route]:AcrossTown?MetroGrid::Cross(GridId):MetroGrid::Avenue(GridId);
        const double AnchorCm=AcrossTown?Focus.X:Focus.Y;
        auto InBounds=[&](double AlongCm)
        {
            if (LocalRoute) return true;
            if (!ZoneSix::RoadAllowed(AcrossTown?AlongCm:X,AcrossTown?X:AlongCm)) return false;
            if (AcrossTown) return FMath::Abs(GridId)<=26 && AlongCm<=MetroGrid::Avenue(24) &&
                AlongCm>=(GridId==0?-26000.:MetroGrid::Avenue(-3));
            return GridId>=-3 && GridId<=24 && FMath::Abs(AlongCm)<=MetroGrid::Edge &&
                (GridId>=3 || FMath::Abs(AlongCm)>=14000.);
        };
        auto OnRoute=[&](double Offset,double AlongCm,double Z)
        {
            if (!InBounds(AlongCm)) return FVector(0,0,-1000000.);
            FVector RoutePoint=AcrossTown?FVector(AlongCm,X-Offset,Z):FVector(X+Offset,AlongCm,Z);
            if (!LocalRoute && GrandPark::Inside(RoutePoint.X,RoutePoint.Y))
            {
                if (AcrossTown && GridId==8) RoutePoint.Y=GrandPark::AlongY(AlongCm)-Offset;
                else if (!AcrossTown && GridId==1) RoutePoint.X=GrandPark::AlongX(AlongCm)+Offset;
                else return FVector(0,0,-1000000.);
                RoutePoint.Z+=GrandPark::Height(RoutePoint.X,RoutePoint.Y);
            }
            return RoutePoint;
        };
        for(int32 Lane=0;Lane<(LocalRoute?2:1);++Lane)
        for(int32 J=0; J<11; ++J)
        {
            const bool Bike=J%4==1;
            auto& Vehicle=Crowd[Slot++];
            const int32 BodyType=(J+J/4+Lane+Route)%4;
            const double Roof[]={192,150,114,214};
            const double Nose[]={231,219,226,252};
            Vehicle.Bike=Bike;
            Vehicle.Half=Bike?FVector(38,105,82):FVector(100,Nose[BodyType],Roof[BodyType]*.5);
            if (!Vehicle.Parked)
            {
                double Advance=Elapsed*(LocalRoute?(Lane?705.:1020.):910.);
                // Keep a buffer in front of the bumper, including when a car is left in a lane.
                if (Vehicle.Distance>0. && Vehicle.Ground.Z>-5000.)
                {
                    auto YieldTo=[&](const FVector& Point,double Width,double Length)
                    {
                        const FVector WorldGap=Point-Vehicle.Ground;
                        const FVector Gap=AcrossTown?FVector(-WorldGap.Y,WorldGap.X,WorldGap.Z):WorldGap;
                        if (FMath::Abs(Gap.Z)>180. || FMath::Abs(Gap.X)>Width+Vehicle.Half.X) return;
                        const double AheadCm=Sign*Gap.Y;
                        if (AheadCm>0.)
                            Advance=FMath::Min(Advance,FMath::Max(0.,AheadCm-Length-Vehicle.Half.Y-72.));
                    };
                    if (Riding==INDEX_NONE) YieldTo(GetActorLocation(),45.,45.);
                    for (const auto& Obstacle:Crowd)
                    {
                        if (&Obstacle==&Vehicle || Obstacle.Person || Obstacle.Distance<=0.) continue;
                        if (Obstacle.Life<=0 && T-Obstacle.FellAt>=12.) continue;
                        YieldTo(Obstacle.Ground,Obstacle.Half.X,Obstacle.Half.Y);
                    }
                }
                Vehicle.Distance+=Advance;
                const double Y=Sign*(FMath::Fmod(Vehicle.Distance+J*2390.+X+26000.+Lane*1220.,26300.)-13150.);
                const double PhaseCm=AcrossTown?(-3000.+Sign*2250.):(Focus.Y>7500.?15000.:Focus.Y<-7500.?-15000.:0.);
                const double AlongCm=LocalRoute?Y:MetroGrid::Wrap(PhaseCm+Sign*(Vehicle.Distance+J*4500.),AnchorCm,49500.);
                Vehicle.Ground=OnRoute(Sign*(LocalRoute?180.+360.*Lane:235.),AlongCm,Road);
                Vehicle.Yaw=(Sign>0?0.:180.)-(AcrossTown?90.:0.);
                if (GrandPark::Inside(Vehicle.Ground.X,Vehicle.Ground.Y))
                {
                    const FVector Ahead=OnRoute(Sign*235.,AlongCm+Sign*30.,Road);
                    Vehicle.Yaw=(Ahead-Vehicle.Ground).Rotation().Yaw-90.;
                }
            }
            if (Vehicle.Ground.Z < -5000. || FVector::DistSquared2D(Focus,Vehicle.Ground)>22500.*22500.) continue;
            const double Travel=Vehicle.Distance;
            const FVector P=Vehicle.Ground;
            const FRotator BodyRotation(0,Vehicle.Yaw,0);
            FQuat Heading=BodyRotation.Quaternion();
            if (GrandPark::Inside(P.X,P.Y))
            {
                const FVector GroundUp=FVector(GrandPark::Height(P.X-100,P.Y)-GrandPark::Height(P.X+100,P.Y),
                    GrandPark::Height(P.X,P.Y-100)-GrandPark::Height(P.X,P.Y+100),200.).GetSafeNormal();
                Heading=FQuat::FindBetweenNormals(FVector::UpVector,GroundUp)*Heading;
            }
            auto Place=[&](int32 Type,double Across,double Along,double Up,FVector Size, double Tilt=0.)
            {
                Frames[Type].Emplace(Heading*FRotator(0,0,Tilt).Quaternion(),
                    P+Heading.RotateVector(FVector(Across,Along,Up)),Size*.01);
            };
            if (Vehicle.Life<80 && (Vehicle.Life>0 || T-Vehicle.FellAt<5.))
            {
                for(int32 Puff=0;Puff<6;++Puff)
                {
                    const double Smoke=FMath::Fmod(T*1.35+Puff/6.,1.);
                    Place(ShellBlack,Smoke*36,Vehicle.Half.Y*.7,65+Smoke*225,FVector(32+Smoke*86));
                    if (Vehicle.Life<35)
                        Place(FireFX,Puff*12-30,Vehicle.Half.Y*.5,85,{28,42,95+42*FMath::Sin(T*23+Puff)});
                }
            }
            if (Vehicle.Life<=0)
            {
                if (T-Vehicle.FellAt<12.)
                    Place(Asphalt,0,0,38,{Vehicle.Half.X*1.9,Vehicle.Half.Y*1.85,68},8);
                continue;
            }
            const int32 Paint=Ivory+J%4;
            if (Bike && bDetailedTraffic)
            {
                Frames[BikeStart+J/4].Emplace(Heading,P,FVector(1.));
                Place(Pearl,0,63,89,{16,4,16});
                Place(Tail,0,-74,74,{15,4,5});
                continue;
            }
            if (Bike)
            {
                for(double F : {-1.,1.})
                    Place(Rubber,0,F*71,32,{64,64,18},0);
                // Cylinder axis runs along X for every wheel.
                Place(Paint,0,0,61,{43,135,43});
                Place(Asphalt,0,-29,85,{50,70,11});
                Place(Coat,0,5,116,{48,41,72},Sign*22);
                Place(ShellBlack,0,20,161,{34,36,35});
                Place(Pearl,0,78,80,{23,9,17});
                Place(Tail,0,-74,69,{20,7,10});
                for(double S : {-1.,1.})
                {
                    Place(Asphalt,S*24,-8,69,{14,25,57});
                    Frames[Denim].Add(Segment(P+FVector(S*22,Sign*10,134),P+FVector(S*28,Sign*60,101),13));
                }
            }
            else
            {
                if (bDetailedTraffic)
                {
                    const double LampZ[]={81,65,51,77};
                    const double Axles[]={147,140,146,161};
                    const double Radius=BodyType==0?37.:33.;
                    Frames[CarStart+BodyType].Emplace(Heading,P,FVector(1.));
                    for (double S : {-1.,1.})
                    {
                        Place(Pearl,S*63,Nose[BodyType]+1,LampZ[BodyType],{34,3,3});
                        Place(Tail,S*57,-Nose[BodyType]-1,LampZ[BodyType],{46,3,4});
                        for (double Axle : {-1.,1.})
                        {
                            const FVector Hub=P+Heading.RotateVector(FVector(S*83,Axle*Axles[BodyType],Radius));
                            Frames[RimPart].Emplace(Heading*FQuat(FVector::ForwardVector,-Travel/Radius),
                                Hub,FVector(1.,Radius/33.,Radius/33.));
                        }
                    }
                    continue;
                }
                Place(Paint,0,0,57,{178,403,66});
                Place(Asphalt,0,-15,108,{158,226,51});
                Place(Paint,0,-15,136,{155,215,10});
                Place(Asphalt,0,202,47,{102,7,19});
                for(double S : {-1.,1.})
                {
                    Place(Pearl,62*S,203,71,{43,8,14});
                    Place(Tail,61*S,-203,70,{47,8,11});
                    Place(Paint,S*80,-21,111,{7,9,49});
                    for(double F : {-1.,1.}) Place(Rubber,S*83,F*127,34,{68,68,24});
                }
            }
        }
        for(int32 J=0; J<(LocalRoute?18:9); ++J)
        {
            const double Seed=J*2.39996+X*.001+Sign;
            auto& Walker=Crowd[Slot++];
            Walker.Person=true;
            Walker.Half=FVector(26,24,88);
            if (Walker.Life<=0 && T-Walker.FellAt>12.) continue;
            if (Walker.Life>0 && T>=Walker.StopUntil)
                Walker.Distance+=Elapsed*(T<Walker.PanicUntil?316.:116.+21.*FMath::Cos(.47*T+Seed));
            const double Walk=Walker.Distance;
            const double Along=Sign*(FMath::Fmod(Walk+J*1470.+X+26000.,26500.)-13250.);
            const double PathCm=LocalRoute?Along:MetroGrid::Wrap(Sign*(Walk+J*3150.+X*.12),AnchorCm,28350.);
            const FVector P=OnRoute(Sign*((LocalRoute?850.:989.)+24.*FMath::Sin(Seed+.002*Walk)),PathCm,Road+(LocalRoute?11.5:0.));
            Walker.Ground=P;
            if (P.Z < -5000. || FVector::DistSquared2D(Focus,P)>13200.*13200.) continue;
            if (bDetailedTraffic)
            {
                const int32 Style=J%4;
                const double Height=.94+.025*(J%5);
                const double PedestrianStrideCm=108.+(J%3)*3.;
                const double Cycle=Walk/(PedestrianStrideCm*Height)+J*.37;
                const double Phase=Cycle*2.*PI;
                const double Swing=FMath::Cos(Phase);
                const double Fall=Walker.Life<=0?FMath::Clamp((T-Walker.FellAt)*2.6,0.,1.):0.;
                const FVector PathAhead=OnRoute(Sign*(LocalRoute?850.:989.),PathCm+Sign*90.,Road);
                const double WalkYaw=GrandPark::Inside(P.X,P.Y)?(PathAhead-P).Rotation().Yaw-90.:(Sign>0?0.:180.)-(AcrossTown?90.:0.);
                const FQuat Turn=FRotator(0,WalkYaw,0).Quaternion()*FQuat(FVector::ForwardVector,Fall*1.5707963);
                const FVector Root=P+FVector(0,0,18*Fall);
                const FQuat Chest=Turn*FRotator(0,5*Swing,1.6*FMath::Sin(Phase)).Quaternion();
                const FVector Hip=Root+Turn.RotateVector(FVector(2.*FMath::Sin(Phase),0,75.-2.*FMath::Cos(2.*Phase))*Height);
                Frames[WalkerStart+Style].Emplace(Chest,Hip-Chest.RotateVector(FVector(0,0,82.*Height)),FVector(Height));
                for(double S : {-1.,1.})
                {
                    // Cancel forward travel in stance. Ease into swing with matching endpoint velocity.
                    const double U=FMath::Fmod(Cycle+(S>0?0.:.5),1.);
                    const double V=FMath::Clamp((U-.54)/.46,0.,1.);
                    const double Reach=PedestrianStrideCm*(.27-U+V*V*(3.-2.*V));
                    const double Lift=10.*FMath::Square(FMath::Sin(PI*V));
                    const double Drop=75.-2.*FMath::Cos(2.*Phase)-6.-Lift;
                    // Solve the 40 cm thigh and 35 cm calf in the forward plane.
                    const double Length=FMath::Sqrt(Reach*Reach+Drop*Drop);
                    const double Bend=FMath::Acos(FMath::Clamp((Length*Length+375.)/(80.*Length),-1.,1.));
                    const double Thigh=FMath::Atan2(Reach,Drop)+Bend;
                    const double Calf=FMath::Atan2(Reach-40.*FMath::Sin(Thigh),Drop-40.*FMath::Cos(Thigh));
                    const FVector Socket=Hip+Turn.RotateVector(FVector(S*8,0,0)*Height);
                    const FQuat Upper=Turn*FQuat(FVector::ForwardVector,Thigh);
                    const FVector Knee=Socket+Upper.RotateVector(FVector(0,0,-40.*Height));
                    Frames[JeansPart].Emplace(Upper,Socket,FVector(Height));
                    Frames[ShinPart].Emplace(Turn*FQuat(FVector::ForwardVector,Calf),Knee,FVector(Height));
                    const FVector Foot=Root+Turn.RotateVector(FVector(S*8,Reach,6.+Lift)*Height);
                    Frames[ShoePart].Emplace(Turn*FQuat(FVector::ForwardVector,-.22*FMath::Sin(2.*PI*V)),Foot,FVector(Height));
                    const FVector Shoulder=Hip+Chest.RotateVector(FVector(S*19,0,51)*Height);
                    const FQuat Arm=Turn*FRotator(S*6,0,7.+17.*S*Swing).Quaternion();
                    Frames[SleeveStart+Style].Emplace(Arm,Shoulder,FVector(Height));
                    Frames[ArmStart+Style].Emplace(Arm*FQuat(FVector::ForwardVector,.39-.12*S*Swing),
                        Shoulder+Arm.RotateVector(FVector(0,0,-28.*Height)),FVector(Height));
                }
                continue;
            }
            Frames[Skin].Emplace(FQuat::Identity,P+FVector(0,0,161),FVector(.26,.27,.32));
            Frames[ShellBlack].Emplace(FQuat::Identity,P+FVector(0,-Sign*3,171),FVector(.28,.28,.16));
            Frames[Coat].Emplace(FQuat::Identity,P+FVector(0,0,115),FVector(.49,.35,.75));
            const double Swing=24*FMath::Sin(Walk*.065+J);
            for(double S : {-1.,1.})
            {
                Frames[Asphalt].Add(Segment(P+FVector(S*10,0,91),P+FVector(S*12,S*Swing,5),15));
                Frames[Ivory+J%4].Add(Segment(P+FVector(S*20,0,139),P+FVector(S*26,-S*Swing,82),12));
            }
        }
    }
    check(Slot==Crowd.Num());
    // Pool unshadowed lights for nearby traffic. Fade at the edge of the lighting radius.
    TArray<int32,TInlineAllocator<6>> NearestCars;
    auto RangeSq=[&](int32 Id){return FVector::DistSquared(Focus,Crowd[Id].Ground);};
    for(int32 Id=0;Id<Crowd.Num();++Id)
    {
        const auto& Car=Crowd[Id];
        if (Car.Person || Car.Life<=0 || RangeSq(Id)>4200.*4200.) continue;
        int32 Rank=0;
        while(Rank<NearestCars.Num() && RangeSq(NearestCars[Rank])<=RangeSq(Id)) ++Rank;
        if (Rank>=RoadLights.Num()) continue;
        if (NearestCars.Num()==RoadLights.Num()) NearestCars.Pop();
        NearestCars.Insert(Id,Rank);
    }
    for(int32 I=0;I<RoadLights.Num();++I)
    {
        auto* LampUnit=RoadLights[I].Get();
        if (!LampUnit) continue;
        LampUnit->SetVisibility(I<NearestCars.Num());
        if (I>=NearestCars.Num()) continue;
        const auto& Car=Crowd[NearestCars[I]];
        const FRotator Aim(-8,Car.Yaw+90.,0);
        const FVector Mount=FRotator(0,Car.Yaw,0).RotateVector(FVector(0,Car.Half.Y+4.,Car.Bike?87.:65.));
        LampUnit->SetWorldLocationAndRotation(Car.Ground+Mount,Aim);
        LampUnit->SetIntensity(float((Car.Bike?1900.:4200.)*(1.-RangeSq(NearestCars[I])/(4200.*4200.))));
    }
    for(auto& Wheel : Frames[Rubber]) Wheel.SetRotation(FRotator(90,0,0).Quaternion());
    for(int32 I=0; I<20; ++I)
    {
        const FVector Center=WebCenter(I);
        const FVector Body=Center+FVector(-42,22*FMath::Sin(T+I),-90+180*FMath::Sin(T*.57+I));
        Frames[Silk].Add(Segment(Center+FVector(0,0,430),Body,3));
        Frames[ShellBlack].Emplace(FQuat::Identity,Body+FVector(0,0,34),FVector(.92,1.19,1.49));
        Frames[ShellBlack].Emplace(FQuat::Identity,Body-FVector(0,0,44),FVector(.72,.87,.81));
        for(double S : {-1.,1.})
        {
            Frames[Tail].Emplace(FQuat::Identity,Body+FVector(-35,S*14,-58),FVector(.12,.13,.09));
            for(int32 L=0;L<4;++L)
            {
                const double Reach=L*49.-74.;
                const double Flex=14*FMath::Sin(T*4+L*PI+S);
                const FVector Root=Body+FVector(0,S*27,Reach*.29);
                const FVector Joint=Body+FVector(-38,S*(112-FMath::Abs(Reach)*.38),Reach*1.4+Flex);
                const FVector Foot=Body+FVector(46,S*(174-FMath::Abs(Reach)),Reach*2.55-Flex);
                Frames[ShellBlack].Add(Segment(Root,Joint,17));
                Frames[ShellBlack].Add(Segment(Joint,Foot,11));
            }
        }
    }
    // Recycle a deterministic field around the camera in world space.
    const FVector Observer=GetActorLocation();
    for(double X : Streets)
    for(int32 Row=-5;Row<=5;Row+=2)
    for(int32 K=-5;K<=5;++K)
    {
        const double Breeze=FMath::Sin(1.7*T+Row+.38*K);
        const FVector LightPos(X+K*174.+Breeze*4,Row*2100.+420,Road+581+3.6*K*K);
        Frames[AmberPart].Emplace(FRotator(10*Breeze,0,0),LightPos,FVector(.34,.34,.48));
    }
    // Hinged strips share endpoints so each banner stays pinned to its pole.
    for(double X : Streets)
    for(double S : {-1.,1.})
    for(int32 J=-6;J<=6;++J)
    {
        if (!J) continue;
        FVector Pin(X+S*845,J*2100.+551,Road+412);
        const double Phase=T*2.5+X*.001+J*1.35+S;
        for(int32 K=0;K<9;++K)
        {
            const double Angle=.11+.036*K*FMath::Sin(Phase-K*.46)+.08*FMath::Sin(Phase*1.7);
            const FVector Next=Pin+FVector(0,17*FMath::Sin(Angle),-17*FMath::Cos(Angle));
            Frames[K==7?HemPart:BannerPart].Emplace(FRotator(0,0,FMath::RadiansToDegrees(Angle)),
                (Pin+Next)*.5,FVector(.78,.026,.176));
            Pin=Next;
        }
    }
    // Drifting blossom petals. Fade their motion into the faster rain field.
    for(int32 K=0;K<216;++K)
    {
        const double Phase=T*1.56+K*2.41;
        const double X=Streets[K%3]+920*FMath::Sin(K*3.13)+129*FMath::Cos(Phase*.45);
        const double Y=FMath::Fmod(1667.*K+T*82.+13800,27600.)-13800.+41*FMath::Sin(Phase);
        const double Z=Road+520.-FMath::Fmod(K*213.+T*47.,504.)+5*FMath::Cos(Phase);
        Frames[PetalPart].Emplace(FRotator(Phase*46,K*33,Phase*54),FVector(X,Y,Z),FVector(.108,.053,.013));
    }
    if (bShowRain)
    {
        for(int32 K=0; K<540; ++K)
        {
            auto Wrap=[](double Offset){ return Offset-2800.*FMath::FloorToDouble(Offset/2800.)-1400.; };
            const FVector Drop=Observer+FVector(Wrap(K*941.+T*149.-Observer.X),Wrap(K*1637.+T*66.-Observer.Y),
                Wrap(K*751.-T*1430.-Observer.Z));
            Frames[RainPart].Add(Segment(Drop,Drop+FVector(-3,-1.35,29),.65));
        }
    }
    // Thin hot core and flickering filaments around the firing axis.
    if (bHeating && Palms[1])
    {
        const FVector Origin=Palms[1]->GetComponentLocation();
        Frames[CoreFX].Add(Segment(Origin,BeamEnd,4.5));
        for(double Side : {-1.,1.})
        {
            const FVector Offset=GetActorRightVector()*Side*(3.5+.7*FMath::Sin(T*71));
            Frames[FireFX].Add(Segment(Origin+Offset,BeamEnd+Offset,2.6));
        }
        if (bContact)
        {
            Frames[CoreFX].Emplace(FQuat::Identity,BeamEnd,FVector(.23+HeatTime));
            for(int32 K=0;K<22;++K)
            {
                const double Age=FMath::Fmod(T+K*.113,.28);
                const FVector Speed=SurfaceNormal*315.+FVector(175*FMath::Cos(K*4.),170*FMath::Sin(K*3.),245*FMath::Sin(K*7.));
                const FVector Tip=BeamEnd+Speed*Age-FVector(0,0,490*Age*Age);
                Frames[FireFX].Add(Segment(Tip,Tip+Speed*.032,2.3));
            }
        }
    }
    if (BurstAge<1.)
    {
        const double A=BurstAge;
        if (A<.26) Frames[FireFX].Emplace(FQuat::Identity,BurstAt,FVector(3.*(1.-A/.26)));
        for(int32 K=0;K<48;++K)
        {
            const FVector VelocityFX(320*FMath::Cos(K*2.4),310*FMath::Sin(K*2.4),170.+35*(K%13));
            const FVector Piece=BurstAt+VelocityFX*A-FVector(0,0,490*A*A);
            Frames[K%3?Asphalt:FireFX].Emplace(FRotator(A*480,K*71+A*310,0),Piece,FVector(.32,.16,.24)*(1.-A));
        }
    }
    if (GetCharacterMovement()->IsFlying())
    for(auto* Boot : Boots)
    {
        const FVector Tip=Boot->GetComponentLocation()-Boot->GetUpVector()*8.;
        const FVector Trail=-Boot->GetUpVector()*(49+73*Lean+6*FMath::Cos(T*62));
        Frames[Pulse].Add(Segment(Tip,Tip+Trail,9));
        Frames[Pearl].Add(Segment(Tip,Tip+Trail*.61,10));
    }
    for(int32 I=0; I<CountParts; ++I)
    {
        auto* Pool=StreetParts[I].Get();
        if (!Pool) continue;
        if (Frames[I].IsEmpty())
        {
            if (Pool->GetInstanceCount()>0) Pool->ClearInstances();
            continue;
        }
        if (Pool->GetInstanceCount()!=Frames[I].Num())
        {
            Pool->ClearInstances();
            Pool->AddInstances(Frames[I],false,true);
        }
        else Pool->BatchUpdateInstancesTransforms(0,Frames[I],true,true,true);
    }
}
