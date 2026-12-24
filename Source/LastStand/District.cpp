#include "MetroGrid.h"
#include "Camera/CameraComponent.h"
#include "Math/RotationMatrix.h"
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
enum EStreetPart
{
    Asphalt, Ivory, Ochre, Cherry, Denim, Rubber, Skin, Coat, Pearl, Tail, Silk, ShellBlack,
    CarStart, WalkerStart=CarStart+4, SleeveStart=WalkerStart+4, ArmStart=SleeveStart+4,
    JeansPart=ArmStart+4, ShinPart, ShoePart, BikeStart, RainPart=BikeStart+3, PetalPart,
    AmberPart, GreenSignalPart, BannerPart, HemPart, RimPart, WreckStart, WreckCycle=WreckStart+4, CountParts
};
enum EHarborEffect { RibbonFX, GateFX, WaveFX, SparkFX, FlameFX, SmokeFX, EffectCount };

// The transforms and opacity values travel together. Reuse the render buffers
// when the count is unchanged, and publish all per-instance data in one batch.
struct FEffectBatch
{
    TArray<FTransform> Poses;
    TArray<float> Alpha;

    void Emit(const FQuat& Axes,const FVector& Centre,double Width,double Height,double Strength=1.)
    {
        if (Strength<=.001 || Width<.1 || Height<.1) return;
        Poses.Emplace(Axes,Centre,FVector(Width*.01,Height*.01,1.));
        Alpha.Add(float(FMath::Min(1.,Strength)));
    }

    void Flush(UInstancedStaticMeshComponent* Pool) const
    {
        if (!Pool) return;
        if (Pool->GetInstanceCount()!=Poses.Num())
        {
            Pool->ClearInstances();
            if (!Poses.IsEmpty()) Pool->AddInstances(Poses,false,true);
        }
        else if (!Poses.IsEmpty())
            Pool->BatchUpdateInstancesTransforms(0,Poses,true,true,true);
        for (int32 I=0;I<Alpha.Num();++I)
            Pool->SetCustomDataValue(I,0,Alpha[I],false);
    }
};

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
    auto Pool=[&](UStaticMesh* Mesh,FLinearColor Tint,UMaterialInterface* Finish,bool KeepOriginalMaterial=false)
    {
        auto* Parts=NewObject<UInstancedStaticMeshComponent>(Host);
        Parts->SetMobility(EComponentMobility::Movable);
        Parts->SetStaticMesh(Mesh);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts->SetCanEverAffectNavigation(false);
        Parts->SetCastShadow(Finish!=Lamp);
        if (Finish==Lamp) Parts->SetReceivesDecals(false);
        Parts->RegisterComponent();
        if (!KeepOriginalMaterial)
        {
            if (Finish || CityTint) Parts->SetMaterial(0,Finish?Finish:CityTint);
            if (auto* Paint=Parts->CreateDynamicMaterialInstance(0))
                Paint->SetVectorParameterValue(TEXT("Color"),Tint);
        }
        return Parts;
    };
    const FLinearColor Colors[]={
        {.012f,.025f,.04f},{.8f,.83f,.88f},{1.f,.43f,.025f},{.65f,.02f,.03f},{.04f,.16f,.28f},
        {.011f,.014f,.018f},{.65f,.32f,.18f},{.14f,.24f,.35f},{4.f,3.6f,2.4f},{3.f,.015f,.006f},
        {.31f,.49f,.55f},{.016f,.012f,.03f}};
    static_assert(UE_ARRAY_COUNT(Colors)==CarStart);
    for(int32 I=0;I<CarStart;++I)
        StreetParts.Emplace(Pool(I==Rubber?Tube:(I==Skin||I==Coat||I==ShellBlack?Ball:Cube),
            Colors[I],I==Pearl||I==Tail?Lamp:Alloy));
    auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CrowdPaint.CrowdPaint"));
    auto* Lacquer=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Lacquer.Lacquer"));
    TArray<UStaticMesh*> Models;
    bool bGlbCar[4]={false,false,false,false};
    const TCHAR* CarPaths[]={
        TEXT("/Game/HarborGenerated/Cars/SP0/SP0/StaticMeshes/SP0.SP0"),
        TEXT("/Game/HarborGenerated/Cars/SP1/SP1/StaticMeshes/SP1.SP1"),
        TEXT("/Game/HarborGenerated/Cars/VAN/VAN/StaticMeshes/VAN.VAN"),
        TEXT("/Game/HarborGenerated/Cars/SP3/SP3/StaticMeshes/SP3.SP3")
    };
    for (int32 J=0;J<4;++J)
    {
        UStaticMesh* CarMesh = CarPaths[J] ? LoadObject<UStaticMesh>(nullptr, CarPaths[J]) : nullptr;
        if (CarMesh)
        {
            bGlbCar[J]=true;
            // Cache GLB car bounds & local transforms once so AnimateDistrict does zero heap lookups.
            const FBox B=CarMesh->GetBoundingBox();
            const FVector Sz=B.GetSize();
            const double Scale=(J==2?455.0:445.0)/FMath::Max(FMath::Max(Sz.X,Sz.Y),1.0);
            const FQuat Rot=FRotator(0.0,Sz.X>Sz.Y?90.0:0.0,0.0).Quaternion();
            const FVector Offset=Rot.RotateVector(FVector(-B.GetCenter().X,-B.GetCenter().Y,-B.Min.Z)*Scale)+FVector(0.,0.,2.5);
            const FVector ScaledSz=Rot.RotateVector(Sz*Scale).GetAbs();
            bGlbCarCached[J]=true;
            GlbCarRot[J]=Rot;
            GlbCarOffset[J]=Offset;
            GlbCarScale[J]=Scale;
            GlbHalfW[J]=FMath::Max(ScaledSz.X*0.34,48.);
            GlbFrontY[J]=ScaledSz.Y*0.485;
            GlbLightZ[J]=FMath::Clamp(ScaledSz.Z*0.40,42.,78.);
        }
        else CarMesh=ReadStreetMesh(FString::Printf(TEXT("Motor%d"),J),Paint);
        Models.Add(CarMesh);
    }
    const TCHAR* HumanPaths[]={
        TEXT("/Game/HarborGenerated/Humans/MAN1/MAN1/StaticMeshes/MAN1.MAN1"),
        TEXT("/Game/HarborGenerated/Humans/MAN2/MAN2/StaticMeshes/MAN2.MAN2"),
        TEXT("/Game/HarborGenerated/Humans/MAN3/MAN3/StaticMeshes/MAN3.MAN3")
    };
    bool bGlbWalker[4]={false,false,false,false};
    for (int32 J=0; J<4; ++J)
    {
        const int32 HIdx=J%3;
        UStaticMesh* HMesh=LoadObject<UStaticMesh>(nullptr,HumanPaths[HIdx]);
        if (HMesh)
        {
            bGlbWalker[J]=true;
            if (!bGlbHumanCached[HIdx])
            {
                const FBox B=HMesh->GetBoundingBox();
                const FVector Sz=B.GetSize();
                const double Scale=176.0/FMath::Max(Sz.Z,1.0);
                // Center bottom of feet precisely at Z=0; keep original orientation upright
                const FQuat Rot=FQuat::Identity;
                const FVector Offset=Rot.RotateVector(FVector(-B.GetCenter().X,-B.GetCenter().Y,-B.Min.Z)*Scale);
                bGlbHumanCached[HIdx]=true;
                GlbHumanRot[HIdx]=Rot;
                GlbHumanOffset[HIdx]=Offset;
                GlbHumanScale[HIdx]=Scale;
            }
            Models.Add(HMesh);
        }
        else Models.Add(ReadStreetMesh(FString::Printf(TEXT("Walker%d"),J),Paint));
    }
    for (const TCHAR* Prefix : {TEXT("Sleeve"),TEXT("Arm")})
        for (int32 J=0;J<4;++J)
            Models.Add(ReadStreetMesh(FString::Printf(TEXT("%s%d"),Prefix,J),Paint));
    Models.Add(ReadStreetMesh(TEXT("Jeans"),Paint));
    Models.Add(ReadStreetMesh(TEXT("Shin"),Paint));
    Models.Add(ReadStreetMesh(TEXT("Shoes"),Paint));
    for (int32 K=0;K<3;++K)
        Models.Add(ReadStreetMesh(FString::Printf(TEXT("Cycle%d"),K),Paint));
    bDetailedTraffic=!Models.Contains(nullptr);
    UE_LOG(LogTemp,Display,TEXT("District custom meshes active: %d"),int32(bDetailedTraffic));
    for (int32 Idx=0; Idx<Models.Num(); ++Idx)
    {
        UStaticMesh* Model=Models[Idx];
        const bool bKeepCar=Model && Idx<4 && bGlbCar[Idx];
        const bool bKeepHuman=Model && Idx>=4 && Idx<8 && bGlbWalker[Idx-4];
        const bool bKeep=bKeepCar || bKeepHuman;
        auto* Part=Pool(Model?Model:Cube,FLinearColor::White,nullptr,bKeep);
        if (bKeepCar)
        {
            // Keep high-poly GLB traffic visible far down the elevated highway (zero disappearing pop!).
            Part->SetCastShadow(false);
            Part->SetCullDistances(24000,32000);
        }
        else if (bKeepHuman)
        {
            // Keep uploaded human GLBs exact with original 4K PBR textures & smart distance culling.
            Part->SetCastShadow(false);
            Part->SetCullDistances(6500,11500);
        }
        else if (Model)
            Part->SetMaterial(0,StreetParts.Num()<WalkerStart && Lacquer?Lacquer:Paint);
        StreetParts.Emplace(Part);
    }
    StreetParts.Emplace(Pool(Cube,{.22f,.32f,.39f},Lamp));
    StreetParts.Emplace(Pool(Ball,{1.46f,.44f,.58f},Lamp));
    StreetParts.Emplace(Pool(Ball,{3.1f,1.17f,.34f},Lamp));
    StreetParts.Emplace(Pool(Ball,{0.18f,2.6f,0.85f},Lamp));
    StreetParts.Emplace(Pool(Cube,{.015f,.26f,.32f},nullptr));
    StreetParts.Emplace(Pool(Cube,{.96f,.58f,.13f},Alloy));
    auto* RimMesh=ReadStreetMesh(TEXT("RoadWheel"),Paint);
    StreetParts.Emplace(Pool(RimMesh?RimMesh:Tube,FLinearColor::White,RimMesh?Paint:Alloy));
    // Keep the original body silhouette in the blast instead of switching
    // to a solid box. The fallen bike uses the frame without its rider.
    const FLinearColor Scorched(.046f,.036f,.049f);
    for (int32 I=0;I<4;++I)
    {
        auto* Wreck=Pool(Models[I],Scorched,Alloy);
        Wreck->SetCastShadow(false);
        Wreck->SetCullDistances(10000,15000);
        StreetParts.Emplace(Wreck);
    }
    StreetParts.Emplace(Pool(ReadStreetMesh(TEXT("CycleFrame"),Paint),Scorched,Alloy));
    check(StreetParts.Num()==CountParts);
    const TCHAR* EffectNames[]={TEXT("HeatRibbon"),TEXT("EnergyGate"),TEXT("Shockwave"),
        TEXT("StarSpark"),TEXT("EmberFlame"),TEXT("SmokePlume")};
    static_assert(UE_ARRAY_COUNT(EffectNames)==EffectCount);
    auto* Quad=MakeEffectQuad(Lamp);
    for (const TCHAR* EffectName : EffectNames)
    {
        const FString Asset=FString::Printf(TEXT("/Game/HarborGenerated/%s.%s"),EffectName,EffectName);
        auto* Shader=LoadObject<UMaterialInterface>(nullptr,*Asset);
        if (!Shader)
        {
            UE_LOG(LogTemp, Warning, TEXT("Missing %s. Rebuild the harbor materials."),*Asset);
            EffectParts.AddDefaulted();
            continue;
        }
        auto* Sprites=NewObject<UInstancedStaticMeshComponent>(Host);
        Sprites->SetMobility(EComponentMobility::Movable);
        Sprites->SetStaticMesh(Quad);
        Sprites->SetMaterial(0,Shader);
        Sprites->SetNumCustomDataFloats(1);
        Sprites->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Sprites->SetCanEverAffectNavigation(false);
        Sprites->SetCastShadow(false);
        Sprites->SetReceivesDecals(false);
        Sprites->SetTranslucentSortPriority(EffectParts.Num()==SmokeFX ? 0 : 1);
        Sprites->RegisterComponent();
        EffectParts.Emplace(Sprites);
    }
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
    auto* Light=Pool(Cube,{2.2f,1.32f,.54f},Lamp);
    auto Add=[](UInstancedStaticMeshComponent* Group,FVector P,FVector Size)
    { Group->AddInstance(FTransform(FQuat::Identity,P,Size*.01),true); };
    for(double X : Streets)
    {
        for(double S : {-1.,1.})
        {
            Add(Curb,{X+S*882,0,Road+5},{324,27700,10});
            for(int32 J=-6;J<=6;++J)
            {
                const FVector Base(X+S*746,J*2100.,Road);
                Add(Curb,Base+FVector(0,0,220),{8,8,440});
                Add(Light,Base+FVector(-S*40,0,442),{90,18,7});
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
    auto* Leaves=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/MarketLeaves.MarketLeaves"));
    auto Foliage=[&](const TCHAR* SpeciesName,int32 EndDistance)
    {
        auto* Finish=Leaves?Leaves:Paint;
        auto* CrownMesh=ReadStreetMesh(SpeciesName,Finish);
        if (!CrownMesh) UE_LOG(LogTemp, Warning, TEXT("Missing street foliage %s"),SpeciesName);
        auto* Plants=Pool(CrownMesh,FLinearColor::White,Finish);
        Plants->SetEvaluateWorldPositionOffset(true);
        Plants->SetWorldPositionOffsetDisableDistance(18000);
        Plants->SetCullDistances(EndDistance*3/4,EndDistance);
        return Plants;
    };
    auto* Pink=Foliage(TEXT("Blossom"),42000);
    auto* Green=Foliage(TEXT("Maple"),42000);
    auto* Vines=Foliage(TEXT("Vines"),19000);
    // Short flowering trees along the two winding approaches sit below
    // the taller woodland canopy. Keep the crossing and both verges clear.
    FRandomStream Grove(9142);
    for (int32 PathIndex=0;PathIndex<2;++PathIndex)
    for (double Side : {-1.,1.})
    for (double U=1200.;U<GrandPark::Span-1200.;U+=Grove.FRandRange(980.f,2080.f))
    {
        const double Offset=Side*Grove.FRandRange(810.f,985.f);
        const double X=PathIndex?GrandPark::Left+U:GrandPark::AlongX(GrandPark::South+U)+Offset;
        const double Y=PathIndex?GrandPark::AlongY(X)+Offset:GrandPark::South+U;
        if (FMath::Abs(X-GrandPark::AlongX(Y))<800. || FMath::Abs(Y-GrandPark::AlongY(X))<800.) continue;
        auto* Trees=Grove.FRand()<.28f?Pink:Green;
        const double HeightScale=Grove.FRandRange(.71f,1.42f);
        const double Spread=HeightScale*Grove.FRandRange(.78f,1.04f);
        if (Trees->GetStaticMesh())
            Trees->AddInstance(FTransform(FRotator(0,Grove.FRandRange(-180.f,180.f),0),
                FVector(X,Y,Road+GrandPark::Height(X,Y)-8.),FVector(Spread,Spread,HeightScale)),true);
    }
    auto* Pavestone=Pool(Cube,{.52f,.49f,.44f},nullptr);
    if (auto* Stone=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/HarborRain.HarborRain")))
        Pavestone->SetMaterial(0,Stone);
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
                auto* Trees=IsPink?Pink:Green;
                if (Trees->GetStaticMesh())
                    Trees->AddInstance(FTransform(FRotator(0,Garden.FRandRange(-180,180),0),
                        P+FVector(0,0,41),FVector(Scale)),true);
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
    auto* ShopGlass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CityGlass.CityGlass"));
    auto* Display=Pool(Cube,{.03f,.05f,.07f},ShopGlass?ShopGlass:Alloy);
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
        // Keep ground-floor glazing recessed behind the painted shop artwork instead of covering it.
        Trim(Display,10,0,158,{6,1110,270});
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
                if (Vines->GetStaticMesh())
                    Vines->AddInstance(FTransform(FRotator(0,Garden.FRandRange(-180.f,180.f),0),
                        Wall+FVector(-S*163,Y,494),FVector(1.,1.,Drop*.01)),true);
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
    // Flight and firing track the camera every frame, including between
    // the less frequent traffic simulation updates.
    AnimateEffects();
    if (StreetParts.Num()!=CountParts || StreetStep<.016f) return;
    const double Elapsed=StreetStep;
    StreetStep=0;
    const FVector Focus=GetActorLocation();
    constexpr int32 Legacy=UE_ARRAY_COUNT(Streets);
    constexpr int32 Routes=Legacy+3+5;
    Crowd.SetNum(Legacy*60+(Routes-Legacy)*30);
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
            if (LocalRoute)
                return FMath::Abs(AlongCm)<=15200. && X>-21000. && X<ZoneSix::WestBank;
            const double WX=AcrossTown?AlongCm:X;
            const double WY=AcrossTown?X:AlongCm;
            // Keep street traffic strictly inside connected paved city avenues (never ending at the beach or ocean!).
            if (WX<MetroGrid::Avenue(0) || WX>MetroGrid::Avenue(19) || FMath::Abs(WY)>215000.) return false;
            if (GrandPark::Inside(WX,WY)) return false;
            if (!ZoneSix::RoadAllowed(WX,WY)) return false;
            if (AcrossTown) return FMath::Abs(GridId)<=22 && AlongCm<=MetroGrid::Avenue(19) && AlongCm>=MetroGrid::Avenue(0);
            // Elevated Perimeter Ring Highway (EmitFlyCar) owns AVE 02 (GridId==1) & AVE 13 (GridId==12) cleanly!
            if (GridId==1 || GridId==12) return false;
            return GridId>=0 && GridId<=19 && FMath::Abs(AlongCm)<=215000.;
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
        for(int32 J=0; J<6; ++J)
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
                const double Y=Sign*(FMath::Fmod(Vehicle.Distance+J*4550.+X+27200.+Lane*2275.,27300.)-13650.);
                // Remove Focus-triggered phase jump & wrap well outside visibility radius (640m span!) so cars never pop into view!
                const double PhaseCm=AcrossTown?(-3000.+Sign*2250.):0.;
                const double AlongCm=LocalRoute?Y:MetroGrid::Wrap(PhaseCm+Sign*(Vehicle.Distance+J*10600.),AnchorCm,64000.);
                Vehicle.Ground=OnRoute(Sign*(LocalRoute?180.+360.*Lane:235.),AlongCm,Road);
                Vehicle.Yaw=(Sign>0?0.:180.)-(AcrossTown?90.:0.);
            }
            // Route 0 (AVE 02 X=-3000) vehicles are seamlessly owned by EmitFlyCar continuously from Y=-14000 up the flyover!
            if (LocalRoute && Route==0) continue;
            if (Vehicle.Ground.Z < -5000. || FVector::DistSquared2D(Focus,Vehicle.Ground)>14000.*14000.) continue;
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
            const double Axles[]={147,140,146,161};
            const double Radius=BodyType==0?37.:33.;
            auto Wheels=[&](const FQuat& Rotation,const FVector& Centre)
            {
                const auto Spin=Rotation*FQuat(FVector::ForwardVector,-Travel/Radius);
                for (double Side : {-1.,1.})
                for (double Axle : {-1.,1.})
                {
                    const FVector Hub=Centre+Rotation.RotateVector(FVector(Side*83,Axle*Axles[BodyType],Radius));
                    Frames[RimPart].Emplace(Spin,Hub,FVector(1.,Radius/33.,Radius/33.));
                }
            };
            if (Vehicle.Life<=0)
            {
                const double Age=T-Vehicle.FellAt;
                const int32 Remnant=Bike?WreckCycle:WreckStart+BodyType;
                if (Age>=12. || !StreetParts[Remnant]->GetStaticMesh()) continue;
                // A short ballistic kick, then settle on the road normal.
                const double Lift=FMath::Max(0.,Age*(286.-490.*Age));
                const double Fall=FMath::Min(1.,Age/.56);
                // At rest the bike's mirror and engine guard touch the road.
                // The car settles onto its suspension with all tyres planted.
                const double Roll=(Bike?1.373:.052)*Fall*Fall;
                const FQuat Tilted=Heading*FQuat(FVector::RightVector,Roll);
                const double Rise=(Bike?12.8:83.)*FMath::Sin(Roll);
                const FVector Landing=P+Heading.RotateVector(FVector(0,0,Lift));
                const FVector Base=Landing+Heading.RotateVector(FVector(0,0,Rise));
                FTransform WreckXform(Tilted,Base,FVector(1.,1.,Bike?1.:1.-.25*Fall));
                if (!Bike && bGlbCarCached[BodyType])
                    WreckXform=FTransform(GlbCarRot[BodyType],GlbCarOffset[BodyType],FVector(GlbCarScale[BodyType]))*WreckXform;
                Frames[Remnant].Emplace(WreckXform);
                if (!Bike && !bGlbCarCached[BodyType])
                    Wheels(Heading,Landing);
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
                    if (bGlbCarCached[BodyType])
                    {
                        // Keep uploaded GLB car designs clean as-is — NO blinding front white flash bars!
                        Frames[CarStart+BodyType].Emplace(Heading*GlbCarRot[BodyType],P+Heading.RotateVector(GlbCarOffset[BodyType]),FVector(GlbCarScale[BodyType]));
                        for (double S : {-1.,1.})
                            Place(Tail,S*GlbHalfW[BodyType],-GlbFrontY[BodyType],GlbLightZ[BodyType]+4.,{22,3,5});
                        continue;
                    }
                    const double LampZ[]={81,65,51,77};
                    Frames[CarStart+BodyType].Emplace(Heading,P,FVector(1.));
                    Wheels(Heading,P);
                    for (double S : {-1.,1.})
                    {
                        Place(Pearl,S*63,Nose[BodyType]+1,LampZ[BodyType],{34,3,3});
                        Place(Tail,S*57,-Nose[BodyType]-1,LampZ[BodyType],{46,3,4});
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
            const bool Fallen=Walker.Life<=0;
            if (Fallen && T-Walker.FellAt>12.) continue;
            const bool Panicked=!Fallen && T<Walker.PanicUntil;
            FVector P=Walker.Ground;
            double WalkYaw=(Sign>0?0.:180.)-(AcrossTown?90.:0.);
            double PathCm=0.;
            if (Fallen && Walker.bKnockInit)
            {
                // Ballistic launch, gravity, road bounce and natural tumble to rest.
                Walker.Ground+=Walker.KnockVel*Elapsed;
                Walker.KnockVel.Z-=980.*Elapsed;
                const double FloorZ=GrandPark::Inside(Walker.Ground.X,Walker.Ground.Y)?
                    (Road+GrandPark::Height(Walker.Ground.X,Walker.Ground.Y)):Walker.FallFloorZ;
                if (Walker.Ground.Z<=FloorZ)
                {
                    Walker.Ground.Z=FloorZ;
                    if (Walker.KnockVel.Z<-110.) Walker.KnockVel.Z=-Walker.KnockVel.Z*0.24;
                    else Walker.KnockVel.Z=0.;
                    Walker.KnockVel.X*=FMath::Pow(0.08,Elapsed);
                    Walker.KnockVel.Y*=FMath::Pow(0.08,Elapsed);
                    Walker.FallSpin*=FMath::Pow(0.10,Elapsed);
                }
                const double FallAge=T-Walker.FellAt;
                const double FlatT=FMath::Clamp(FallAge*2.8,0.,1.);
                Walker.FallPitch=FMath::Lerp(Walker.FallPitch,1.52,FMath::Clamp(FlatT*Elapsed*8.,0.,1.));
                Walker.FallRoll+=Walker.FallSpin*Elapsed;
                P=Walker.Ground;
                WalkYaw=Walker.Yaw;
            }
            else
            {
                if (!Fallen && T>=Walker.StopUntil)
                    Walker.Distance+=Elapsed*(Panicked?360.:118.+22.*FMath::Cos(.47*T+Seed));
                const double Walk=Walker.Distance;
                const double Along=Sign*(FMath::Fmod(Walk+J*1470.+X+29200.,29600.)-14800.);
                PathCm=LocalRoute?Along:MetroGrid::Wrap(Sign*(Walk+J*3150.+X*.12),AnchorCm,28350.);
                // Keep pedestrians on outer sidewalks cleanly clear of the flyover ramp width on AVE 02
                const double SideOff=(LocalRoute && Route==0)?990.:(LocalRoute?850.:989.);
                P=OnRoute(Sign*(SideOff+24.*FMath::Sin(Seed+.002*Walk)),PathCm,Road+(LocalRoute?11.5:0.));
                Walker.Ground=P;
                const FVector PathAhead=OnRoute(Sign*(LocalRoute?850.:989.),PathCm+Sign*90.,Road);
                WalkYaw=GrandPark::Inside(P.X,P.Y)?(PathAhead-P).Rotation().Yaw-90.:(Sign>0?0.:180.)-(AcrossTown?90.:0.);
                Walker.Yaw=WalkYaw;
                Walker.FallFloorZ=P.Z;
            }
            if (P.Z < -5000. || FVector::DistSquared2D(Focus,P)>13200.*13200.) continue;
            if (bDetailedTraffic)
            {
                const int32 Style=J%4;
                const double Height=.94+.025*(J%5);
                const double Walk=Walker.Distance;
                const double PedestrianStrideCm=(Panicked?138.:108.)+(J%3)*3.;
                const double Cycle=Walk/(PedestrianStrideCm*Height)+J*.37;
                const double Phase=Cycle*2.*PI;
                const double Swing=FMath::Cos(Phase);
                const double Fall=Fallen?FMath::Clamp((T-Walker.FellAt)*2.6,0.,1.):0.;
                const double RunLean=Panicked?14.:2.5;
                const double RunBob=Panicked?4.8:2.;
                const FQuat Turn=Fallen?
                    (FRotator(0,WalkYaw,0).Quaternion()*FQuat(FVector::ForwardVector,Walker.FallPitch)*FQuat(FVector::RightVector,FMath::Clamp(Walker.FallRoll,-0.6,0.6))):
                    FRotator(0,WalkYaw,0).Quaternion();
                const FVector Root=P+FVector(0,0,15.*Fall);
                const int32 HIdx=Style%3;
                if (bGlbHumanCached[HIdx])
                {
                    // Smooth natural walking/running gait motion (step bob, hip roll, shoulder twist & stride lean)
                    // applied cleanly across ALL MAN1, MAN2, MAN3 pedestrians at exact 176cm height!
                    const double StepAmp=FMath::Abs(FMath::Sin(Phase));
                    const double Bob=Fallen?0.:StepAmp*(Panicked?7.5:3.8);
                    const double SwayYaw=Fallen?0.:(Panicked?8.5:4.2)*Swing;
                    const double HipRoll=Fallen?0.:(Panicked?5.5:2.8)*FMath::Sin(Phase);
                    const double LeanPitch=Fallen?0.:(Panicked?13.5:3.6+1.4*StepAmp);
                    const FQuat BodyQ=Turn*FRotator(HipRoll,SwayYaw,LeanPitch).Quaternion();
                    const FVector BasePos=Root+FVector(0.,0.,Bob)+BodyQ.RotateVector(GlbHumanOffset[HIdx]*Height);
                    Frames[WalkerStart+Style].Emplace(BodyQ*GlbHumanRot[HIdx],BasePos,FVector(GlbHumanScale[HIdx]*Height));
                    continue;
                }
                const FQuat Chest=Turn*FRotator(0,(Panicked?10.:5.5)*Swing,RunLean+2.4*FMath::Sin(Phase)).Quaternion();
                const FVector Hip=Root+Turn.RotateVector(FVector(2.5*FMath::Sin(Phase),0,75.-RunBob*FMath::Cos(2.*Phase))*Height);
                Frames[WalkerStart+Style].Emplace(Chest,Hip-Chest.RotateVector(FVector(0,0,82.*Height)),FVector(Height));
                for(double S : {-1.,1.})
                {
                    // Cancel forward travel in stance. Ease into swing with matching endpoint velocity.
                    const double U=FMath::Fmod(Cycle+(S>0?0.:.5),1.);
                    const double V=FMath::Clamp((U-.54)/.46,0.,1.);
                    const double Reach=PedestrianStrideCm*(.27-U+V*V*(3.-2.*V));
                    const double Lift=(Panicked?22.:11.)*FMath::Square(FMath::Sin(PI*V));
                    const double Drop=75.-RunBob*FMath::Cos(2.*Phase)-6.-Lift;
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
                    Frames[ShoePart].Emplace(Turn*FQuat(FVector::ForwardVector,-.26*FMath::Sin(2.*PI*V)),Foot,FVector(Height));
                    const FVector Shoulder=Hip+Chest.RotateVector(FVector(S*19,0,51)*Height);
                    const double ArmSwing=Panicked?36.:19.;
                    const FQuat Arm=Fallen?
                        (Turn*FRotator(S*24.,0,S*48.*Fall).Quaternion()):
                        (Turn*FRotator(S*6,0,7.+ArmSwing*S*Swing).Quaternion());
                    Frames[SleeveStart+Style].Emplace(Arm,Shoulder,FVector(Height));
                    Frames[ArmStart+Style].Emplace(Arm*FQuat(FVector::ForwardVector,Panicked?.85:.39-.12*S*Swing),
                        Shoulder+Arm.RotateVector(FVector(0,0,-28.*Height)),FVector(Height));
                }
                continue;
            }
            Frames[Skin].Emplace(FQuat::Identity,P+FVector(0,0,161),FVector(.26,.27,.32));
            Frames[ShellBlack].Emplace(FQuat::Identity,P+FVector(0,-Sign*3,171),FVector(.28,.28,.16));
            Frames[Coat].Emplace(FQuat::Identity,P+FVector(0,0,115),FVector(.49,.35,.75));
            const double Swing=24*FMath::Sin(Walker.Distance*.065+J);
            for(double S : {-1.,1.})
            {
                Frames[Asphalt].Add(Segment(P+FVector(S*10,0,91),P+FVector(S*12,S*Swing,5),15));
                Frames[Ivory+J%4].Add(Segment(P+FVector(S*20,0,139),P+FVector(S*26,-S*Swing,82),12));
            }
        }
    }
    check(Slot==Crowd.Num());
    // === ENDLESS CLOSED 4-SIDED PERIMETER HIGHWAY RING (64 live cars flowing continuously, ZERO endpoints!) ===
    {
        constexpr double FlyZ=2650.;
        const double SouthAveX=MetroGrid::Avenue(1);   // -3000 (AVE 02)
        const double NorthStY=MetroGrid::Cross(13);    // +123000 (N 13 ST)
        const double EastAveX=MetroGrid::Avenue(12);   // +195000 (AVE 13)
        const double SouthStY=MetroGrid::Cross(-19);   // -177000 (S 19 ST)
        constexpr double CurveR=7200.;
        const double LM=32800.;                                          // Midtown flat: Y=-16400..+16400
        const double LUp=FVector(0.,42000.-16400.,FlyZ+2020.).Size();    // Ramp UP: +16400..+42000
        const double LNW=(NorthStY-CurveR)-42000.;                       // NS Forest viaduct
        const double LC=0.5*PI*CurveR;                                   // 90 deg curve
        const double LN=(EastAveX-CurveR)-(SouthAveX+CurveR);            // North express viaduct
        const double LE=(NorthStY-CurveR)-(SouthStY+CurveR);             // East Bank express viaduct
        const double LS=(EastAveX-CurveR)-(SouthAveX+CurveR);            // South riverfront viaduct
        const double LSW=-42000.-(SouthStY+CurveR);                      // SW viaduct
        const double LDn=FVector(0.,42000.-16400.,FlyZ+2020.).Size();    // Ramp DOWN: -42000..-16400
        const double TotalL=LM+LUp+LNW+LC+LN+LC+LE+LC+LS+LC+LSW+LDn;
        auto SampleRing=[&](double S, FVector& OutPos, FVector& OutDir)
        {
            S=FMath::Fmod(S+TotalL*100.,TotalL);
            if (S<=LM) { OutPos=FVector(SouthAveX,-16400.+S,-2020.); OutDir=FVector(0.,1.,0.); }
            else if ((S-=LM)<=LUp) { const double t=S/LUp; OutPos=FVector(SouthAveX,FMath::Lerp(16400.,42000.,t),FMath::Lerp(-2020.,FlyZ,t)); OutDir=FVector(0.,25600.,FlyZ+2020.).GetSafeNormal(); }
            else if ((S-=LUp)<=LNW) { OutPos=FVector(SouthAveX,42000.+S,FlyZ); OutDir=FVector(0.,1.,0.); }
            else if ((S-=LNW)<=LC) { const double A=PI-0.5*PI*(S/LC); OutPos=FVector(SouthAveX+CurveR+FMath::Cos(A)*CurveR,NorthStY-CurveR+FMath::Sin(A)*CurveR,FlyZ); OutDir=FVector(FMath::Sin(A),-FMath::Cos(A),0.).GetSafeNormal(); }
            else if ((S-=LC)<=LN) { OutPos=FVector(SouthAveX+CurveR+S,NorthStY,FlyZ); OutDir=FVector(1.,0.,0.); }
            else if ((S-=LN)<=LC) { const double A=0.5*PI*(1.-S/LC); OutPos=FVector(EastAveX-CurveR+FMath::Cos(A)*CurveR,NorthStY-CurveR+FMath::Sin(A)*CurveR,FlyZ); OutDir=FVector(FMath::Sin(A),-FMath::Cos(A),0.).GetSafeNormal(); }
            else if ((S-=LC)<=LE) { OutPos=FVector(EastAveX,NorthStY-CurveR-S,FlyZ); OutDir=FVector(0.,-1.,0.); }
            else if ((S-=LE)<=LC) { const double A=-0.5*PI*(S/LC); OutPos=FVector(EastAveX-CurveR+FMath::Cos(A)*CurveR,SouthStY+CurveR+FMath::Sin(A)*CurveR,FlyZ); OutDir=FVector(FMath::Sin(A),-FMath::Cos(A),0.).GetSafeNormal(); }
            else if ((S-=LC)<=LS) { OutPos=FVector(EastAveX-CurveR-S,SouthStY,FlyZ); OutDir=FVector(-1.,0.,0.); }
            else if ((S-=LS)<=LC) { const double A=-0.5*PI-0.5*PI*(S/LC); OutPos=FVector(SouthAveX+CurveR+FMath::Cos(A)*CurveR,SouthStY+CurveR+FMath::Sin(A)*CurveR,FlyZ); OutDir=FVector(FMath::Sin(A),-FMath::Cos(A),0.).GetSafeNormal(); }
            else if ((S-=LC)<=LSW) { OutPos=FVector(SouthAveX,SouthStY+CurveR+S,FlyZ); OutDir=FVector(0.,1.,0.); }
            else { S-=LSW; const double t=FMath::Clamp(S/LDn,0.,1.); OutPos=FVector(SouthAveX,FMath::Lerp(-42000.,-16400.,t),FMath::Lerp(FlyZ,-2020.,t)); OutDir=FVector(0.,25600.,-(FlyZ+2020.)).GetSafeNormal(); }
        };
        auto EmitFlyCar=[&](const FVector& Pos, const FVector& Dir, int32 BodyType)
        {
            if (FVector::DistSquared2D(Focus,Pos)>28000.*28000.) return;
            const FVector Fwd=Dir.GetSafeNormal();
            const FVector Right=FVector::CrossProduct(Fwd,FVector::UpVector).GetSafeNormal();
            const FVector Up=FVector::CrossProduct(Right,Fwd).GetSafeNormal();
            const FQuat Heading=FRotationMatrix::MakeFromYZ(Fwd,Up).ToQuat();
            if (bDetailedTraffic && bGlbCarCached[BodyType])
            {
                // Keep uploaded GLB flyover cars clean with NO extra front lighting flash bars.
                Frames[CarStart+BodyType].Emplace(Heading*GlbCarRot[BodyType],Pos+Heading.RotateVector(GlbCarOffset[BodyType]),FVector(GlbCarScale[BodyType]));
                for (double S : {-1.,1.})
                    Frames[Tail].Emplace(Heading,Pos+Heading.RotateVector(FVector(S*GlbHalfW[BodyType],-GlbFrontY[BodyType],GlbLightZ[BodyType]+4.)),FVector(.22,.03,.05));
            }
            else
            {
                const int32 Paint=Ochre+BodyType;
                Frames[Paint].Emplace(Heading,Pos+Heading.RotateVector(FVector(0,0,57)),FVector(1.78,4.03,.66));
                Frames[Asphalt].Emplace(Heading,Pos+Heading.RotateVector(FVector(0,-15,108)),FVector(1.58,2.26,.51));
            }
        };
        // 64 live cars flowing ENDLESSLY in BOTH directions (32 CW + 32 CCW — zero dead ends, zero popping!)
        for (int32 DirIdx=0; DirIdx<2; ++DirIdx)
        {
            const double TravelSign=(DirIdx==0)?1.:-1.;
            const double LaneOff=TravelSign*410.;
            for (int32 C=0; C<32; ++C)
            {
                const double Speed=1750.+(C%3)*240.;
                const double S=C*(TotalL/32.)+TravelSign*T*Speed;
                FVector Center, Dir;
                SampleRing(S,Center,Dir);
                const FVector Right=FVector::CrossProduct(Dir,FVector::UpVector).GetSafeNormal();
                EmitFlyCar(Center+Right*LaneOff,Dir*TravelSign,(C+DirIdx*2)%4);
            }
        }
        // 10 live cars curving down Loop A (exact match to Harbor.cpp horizontal exit!) & continuing east to AVE 13 (X=195000)
        for (int32 C=0; C<10; ++C)
        {
            const double u0=FMath::Fmod(C/10.+T*0.022,1.);
            auto LoopPt=[&](double t)
            {
                if (t<=0.25)
                {
                    const double lt=t/0.25;
                    const double u=1.-lt;
                    return FVector(
                        u*u*u*(SouthAveX+840.) + 3*u*u*lt*(SouthAveX+3200.) + 3*u*lt*lt*16000. + lt*lt*lt*29000.,
                        u*u*u*94000. + 3*u*u*lt*114000. + 3*u*lt*lt*121500. + lt*lt*lt*NorthStY,
                        u*u*u*FlyZ + 3*u*u*lt*FlyZ + 3*u*lt*lt*920. + lt*lt*lt*(-2020.));
                }
                const double rt=(t-0.25)/0.75;
                return FVector(FMath::Lerp(29000.,EastAveX,rt),NorthStY,-2020.);
            };
            const FVector P0=LoopPt(u0), P1=LoopPt(FMath::Min(1.,u0+0.01));
            EmitFlyCar(P0,(P1-P0).GetSafeNormal(),C%4);
        }
    }
    // === TWO ENDLESS 5-CAR ELECTRIC METRO TRAINS orbiting the closed 4-sided metropolitan rail loop! ===
    {
        constexpr double RailZ=-2060.;
        constexpr double RW=-24500., RE=332000., RS=-216000., RN=128000.;
        const double LenX=RE-RW, LenY=RN-RS;
        const double Perim=2.*(LenX+LenY);
        auto SampleRail=[&](double S, double Off, FVector& OutP, FRotator& OutR)
        {
            S=FMath::Fmod(S+Perim*100.,Perim);
            if (S<=LenX) { OutP=FVector(RW+S,RN+Off,RailZ+175.); OutR=FRotator(0,0,0); }
            else if ((S-=LenX)<=LenY) { OutP=FVector(RE+Off,RN-S,RailZ+175.); OutR=FRotator(0,-90,0); }
            else if ((S-=LenY)<=LenX) { OutP=FVector(RE-S,RS-Off,RailZ+175.); OutR=FRotator(0,180,0); }
            else { S-=LenX; OutP=FVector(RW-Off,RS+S,RailZ+175.); OutR=FRotator(0,90,0); }
        };
        for (int32 Trk=0; Trk<2; ++Trk)
        {
            const double Dir=(Trk==0)?1.:-1.;
            const double TrackOff=(Trk==0)?-400.:400.;
            const double HeadS=T*2800.*Dir+Trk*(Perim*0.5);
            for (int32 Car=0; Car<5; ++Car)
            {
                FVector CP; FRotator CR;
                SampleRail(HeadS-Dir*Car*2780.,TrackOff,CP,CR);
                if (FVector::DistSquared2D(Focus,CP)>32000.*32000.) continue;
                const FQuat RQ=CR.Quaternion();
                Frames[Trk==0?Denim:Ivory].Emplace(RQ,CP,FVector(26.2,2.95,3.05));
                Frames[Asphalt].Emplace(RQ,CP+FVector(0,0,158.),FVector(26.4,3.02,.18));
                Frames[Pearl].Emplace(RQ,CP+RQ.RotateVector(FVector(0,-150.,35.)),FVector(22.4,.08,.82));
                Frames[Pearl].Emplace(RQ,CP+RQ.RotateVector(FVector(0,150.,35.)),FVector(22.4,.08,.82));
                if (Car==0) Frames[Pearl].Emplace(RQ,CP+RQ.RotateVector(FVector(Dir*1320.,0,-40.)),FVector(.10,1.50,.38));
                if (Car==4) Frames[Tail].Emplace(RQ,CP+RQ.RotateVector(FVector(-Dir*1320.,0,-40.)),FVector(.10,1.50,.38));
            }
        }
    }
    // Solid vehicle collision push-out for the pilot on foot (prevents walking through cars).
    if (Riding==INDEX_NONE && !GetCharacterMovement()->IsFlying())
    {
        const FVector PlayerPos=GetActorLocation();
        constexpr double PlayerPad=42.;
        for (const auto& Veh : Crowd)
        {
            if (Veh.Person || Veh.Life<=0) continue;
            if (FVector::DistSquared2D(PlayerPos,Veh.Ground)>420.*420.) continue;
            if (FMath::Abs(PlayerPos.Z-(Veh.Ground.Z+Veh.Half.Z))>Veh.Half.Z+95.) continue;
            const FRotator YawR(0,Veh.Yaw,0);
            const FVector Rel=YawR.UnrotateVector(PlayerPos-Veh.Ground);
            const double PenX=(Veh.Half.X+PlayerPad)-FMath::Abs(Rel.X);
            const double PenY=(Veh.Half.Y+PlayerPad)-FMath::Abs(Rel.Y);
            if (PenX>0. && PenY>0.)
            {
                FVector PushLocal=FVector::ZeroVector;
                if (PenX<PenY) PushLocal.X=Rel.X>=0.?PenX:-PenX;
                else PushLocal.Y=Rel.Y>=0.?PenY:-PenY;
                SetActorLocation(PlayerPos+YawR.RotateVector(PushLocal),false,nullptr,ETeleportType::TeleportPhysics);
            }
        }
    }
    // 24 animated beachgoers in colorful swimsuits strolling across the 3-sided ocean beach peninsula!
    for (int32 B=0; B<24; ++B)
    {
        const double Seed=B*1.73;
        const double Phase=T*(B%3==0?2.1:1.3)+Seed;
        const double BX=-43000.+9800.*FMath::Sin(T*0.035+Seed*2.1);
        const double BY=8400.*FMath::Cos(T*0.028+Seed*1.6);
        const FVector BP(BX,BY,-2035.);
        if (FVector::DistSquared2D(Focus,BP)>18000.*18000.) continue;
        const double Swing=22.*FMath::Sin(Phase);
        const int32 SuitTint=(B%4==0)?Cherry:(B%4==1)?Ochre:(B%4==2)?Denim:Ivory;
        Frames[Skin].Emplace(FQuat::Identity,BP+FVector(0,0,158),FVector(.24,.25,.28));          // Head
        Frames[ShellBlack].Emplace(FQuat::Identity,BP+FVector(0,0,170),FVector(.26,.26,.14));    // Hair
        Frames[Skin].Emplace(FQuat::Identity,BP+FVector(0,0,126),FVector(.42,.26,.38));          // Bare torso / shoulders
        Frames[SuitTint].Emplace(FQuat::Identity,BP+FVector(0,0,98),FVector(.44,.29,.22));       // Colorful swim trunks / bottoms
        if (B%2==1) Frames[SuitTint].Emplace(FQuat::Identity,BP+FVector(0,0,128),FVector(.44,.28,.13)); // Bikini/swim top
        for (double S : {-1.,1.})
        {
            Frames[Skin].Add(Segment(BP+FVector(S*10,0,88),BP+FVector(S*11,S*Swing,4),12));
            Frames[Skin].Add(Segment(BP+FVector(S*21,0,136),BP+FVector(S*24,-S*Swing,88),9));
        }
    }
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
        LampUnit->SetVisibility(bStorm && I<NearestCars.Num());
        if (!bStorm || I>=NearestCars.Num()) continue;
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
    // Animated Red / Amber / Green traffic signals at nearby MetroGrid intersections.
    const double SigPhase=FMath::Fmod(T,14.);
    const int32 NsSig=SigPhase<5.?GreenSignalPart:(SigPhase<7.?AmberPart:Tail);
    const int32 EwSig=(SigPhase>=7. && SigPhase<12.)?GreenSignalPart:(SigPhase>=12.?AmberPart:Tail);
    for (int32 Col=0; Col<18; ++Col)
    {
        const double Left=MetroGrid::Avenue(Col);
        if (FMath::Abs(Left+9000.-Focus.X)>26000.) continue;
        for (int32 Row=-18; Row<=18; ++Row)
        {
            if (Col<3 && (Row==-1 || Row==0)) continue;
            const double South=MetroGrid::Cross(Row), North=MetroGrid::Cross(Row+1);
            if (FMath::Abs((South+North)*.5-Focus.Y)>24000.) continue;
            for (int32 TS : {-1, 1})
            {
                const double PX=TS>0?Left+860.:Left+17140.;
                const double PY=TS>0?South+920.:North-920.;
                const double NsOff=NsSig==GreenSignalPart?-36.:(NsSig==AmberPart?0.:36.);
                const double EwOff=EwSig==GreenSignalPart?-36.:(EwSig==AmberPart?0.:36.);
                Frames[EwSig].Emplace(FQuat::Identity,FVector(PX-TS*340.+NsOff,PY,-1495),FVector(.24,.44,.24));
                Frames[NsSig].Emplace(FQuat::Identity,FVector(PX,PY-TS*320.+EwOff,-1520),FVector(.44,.24,.24));
            }
        }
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

void AHarborPilot::StartBurst(const FVector& Centre)
{
    // A pile-up can detonate several vehicles on one frame. Bound the cost
    // without overwriting every preceding explosion with the final one.
    if (StreetBursts.Num()>=12) StreetBursts.RemoveAt(0);
    StreetBursts.Add(FStreetBurst{Centre,StreetClock});
}

void AHarborPilot::AnimateEffects()
{
    const auto* Lens=FindComponentByClass<UCameraComponent>();
    if (!Lens || EffectParts.Num()!=EffectCount) return;
    const FVector Eye=Lens->GetComponentLocation();
    const FQuat Face=FRotationMatrix::MakeFromXY(Lens->GetRightVector(),Lens->GetUpVector()).ToQuat();
    const double T=StreetClock;
    FEffectBatch FX[EffectCount];
    auto Star=[&](const FVector& At,double Size,double Angle,double Strength)
    {
        FX[SparkFX].Emit(Face*FQuat(FVector::UpVector,Angle),At,Size,Size,Strength);
    };
    auto Ribbon=[&](const FVector& A,const FVector& B,double Width,double Strength)
    {
        const FVector Span=B-A;
        const double LengthCm=Span.Size();
        if (LengthCm<.1) return;
        const FQuat Axes=FRotationMatrix::MakeFromXZ(Span,Eye-A).ToQuat();
        FX[RibbonFX].Emit(Axes,(A+B)*.5,LengthCm,Width,Strength);
    };

    if (Stage==0)
    {
        // Rotate the markers in a fixed YZ plane. The luminous rim and
        // mission trigger use the same radius.
        const double Diameter=GateRadius*2./.78;
        const FQuat GateAxes=FRotationMatrix::MakeFromXY(FVector::RightVector,FVector::UpVector).ToQuat();
        FX[GateFX].Emit(GateAxes,Objective(),Diameter,Diameter);
    }
    if (bHeating && Palms[1])
    {
        const FVector Origin=Palms[1]->GetComponentLocation();
        Ribbon(Origin,BeamEnd,54.,1.);
        Star(Origin,43.+5.*FMath::Sin(T*26.),T*3.,.92);
        if (bContact)
        {
            const FVector HitCentre=BeamEnd+SurfaceNormal*4.;
            Star(HitCentre,72.+HeatTime*110.,T*5.,1.);
            const FQuat FaceHit=FQuat::FindBetweenNormals(FVector::UpVector,SurfaceNormal);
            const double Phase=FMath::Fmod(T*3.6,1.);
            FX[WaveFX].Emit(FaceHit,HitCentre,24.+116.*Phase,24.+116.*Phase,1.-Phase);
            for (int32 K=0;K<18;++K)
            {
                const double Age=FMath::Fmod(T+K*.113,.31);
                const double Speed=140.+31.*(K%6);
                const FVector Spray=FaceHit.RotateVector(FVector(Speed*FMath::Cos(K*2.4),
                    Speed*FMath::Sin(K*2.4),110.+27.*(K%5)));
                const FVector At=HitCentre+Spray*Age-FVector(0,0,490.*Age*Age);
                Star(At,12.+4.*(K%4),T*6.+K,1.-Age/.31);
            }
        }
    }
    // Dynamic rolling ocean surf waves along the entire continuous West Coast shoreline (tracks camera Y!).
    if (Eye.X<-12000. && Eye.X>-95000. && Eye.Y>-248000. && Eye.Y<206000.)
    {
        const double BaseY=FMath::FloorToDouble(Eye.Y/1800.)*1800.;
        for (int32 W=-10; W<=10; ++W)
        {
            const double Yw=BaseY+W*1800.;
            if (Yw<-246000. || Yw>202000.) continue;
            const double Surge=FMath::Fmod(T*0.38+W*0.17+10.,1.);
            const double Alpha=FMath::Sin(PI*Surge)*0.60;
            const double Xw=-54200.+Surge*3600.;
            FX[WaveFX].Emit(FQuat::Identity,FVector(Xw,Yw,-2093.),920.+Surge*480.,920.+Surge*480.,Alpha);
        }
    }
    // Subtle sunlit floating daylight atmosphere motes around the camera for volumetric GTA depth.
    if (!bStorm)
    {
        for (int32 M=0; M<18; ++M)
        {
            const double Sx=FMath::Fmod(M*613.+T*32.-Eye.X+220000.,4400.)-2200.;
            const double Sy=FMath::Fmod(M*971.+T*18.-Eye.Y+220000.,4400.)-2200.;
            const double Sz=FMath::Fmod(M*409.+FMath::Sin(T*.5+M)*120.-Eye.Z+220000.,2400.)-1200.;
            const float Twinkle=0.07f+0.09f*(0.5f+0.5f*FMath::Sin(T*1.8+M*2.1));
            Star(Eye+FVector(Sx,Sy,Sz),7.+(M%3)*3.,T*0.4+M,Twinkle);
        }
    }
    if (bSwimming && Riding==INDEX_NONE)
    {
        // Expanding white water ripple rings and splash spray around the swimming pilot.
        const FVector WaterPt(GetActorLocation().X,GetActorLocation().Y,-2096.);
        const double MoveSpd=GetVelocity().Size2D();
        const int32 Rings=MoveSpd>80.?3:2;
        for (int32 R=0; R<Rings; ++R)
        {
            const double P=FMath::Fmod(T*(MoveSpd>80.?1.25:0.55)+R*(1./Rings),1.);
            const double Dia=72.+P*(MoveSpd>80.?360.:220.);
            FX[WaveFX].Emit(FQuat::Identity,WaterPt,Dia,Dia,(1.-P)*0.72);
        }
        if (MoveSpd>120.)
        {
            for (int32 S=0; S<6; ++S)
            {
                const double Age=FMath::Fmod(T+S*0.09,0.34);
                const double Ang=S*1.047+T*3.;
                const FVector Spray=FVector(95.*FMath::Cos(Ang),95.*FMath::Sin(Ang),120.)*Age-FVector(0,0,420.*Age*Age);
                Star(WaterPt+Spray+FVector(0,0,6.),14.+4.*(S%3),T*4.+S,1.-Age/0.34);
            }
        }
    }
    if (GetCharacterMovement()->IsFlying() && !bSwimming && Riding==INDEX_NONE)
    {
        const double FlySpeed=GetVelocity().Size2D();
        const double Thrust=FMath::Clamp(FlySpeed/1400.,0.,1.5);
        const FVector BackDir=(-GetActorForwardVector()*0.45-GetActorUpVector()*0.89).GetSafeNormal();
        auto RepulsorJet=[&](const FVector& Nozzle,const FVector& Dir,double Length,double BaseWidth,double Power)
        {
            const FVector Tip=Nozzle+Dir*Length;
            // Layer 1: tight incandescent white-blue core jet.
            Ribbon(Nozzle,Tip,BaseWidth,Power);
            // Layer 2: tapering 3-segment ionized plasma cone (looks 3D from every angle).
            for (int32 Seg=0; Seg<3; ++Seg)
            {
                const double F=0.14+Seg*0.26;
                const double Taper=1.-Seg*0.28;
                FX[FlameFX].Emit(Face,Nozzle+Dir*(Length*F),BaseWidth*1.45*Taper,Length*0.34*Taper,Power*(0.82-Seg*0.22));
            }
            // Layer 3: crisp Mach shock diamonds along the plume axis.
            for (int32 D=0; D<3; ++D)
            {
                const double F=0.16+D*0.24;
                const double Flicker=0.85+0.25*FMath::Sin(T*64.+D*1.7);
                Star(Nozzle+Dir*(Length*F),BaseWidth*(1.05-D*0.24)*Flicker,T*7.+D,Power*(0.95-D*0.26));
            }
            // Layer 4: subtle vapor/heat haze trail during fast acceleration.
            if (Power>0.75)
                FX[SmokeFX].Emit(Face,Tip+Dir*28.,BaseWidth*2.1,BaseWidth*2.1,0.16);
        };
        for (auto* Boot : Boots)
        {
            if (!Boot) continue;
            const FVector Nozzle=Boot->GetComponentLocation()-Boot->GetUpVector()*8.;
            const double Len=46.+82.*Lean+36.*Thrust+6.*FMath::Cos(T*58.);
            RepulsorJet(Nozzle,-Boot->GetUpVector(),Len,14.+5.*Thrust,0.92);
        }
        // Realistic dual-hand repulsor thrusters when accelerating in flight.
        if (Lean>.18f || FlySpeed>480.)
        {
            const double HandPower=FMath::Clamp((FlySpeed-350.)/950.,0.35,1.25);
            for (int32 H=0; H<2; ++H)
            {
                if (!Palms[H] || (H==1 && bHeating)) continue;
                const double Len=52.+96.*HandPower+7.*FMath::Sin(T*62.+H*2.);
                RepulsorJet(Palms[H]->GetComponentLocation(),BackDir,Len,11.+4.*HandPower,HandPower);
            }
        }
        if (SuitGlow.IsValid())
        {
            SuitGlow->SetWorldLocation(GetActorLocation()+FVector(0,0,-75.));
            SuitGlow->SetIntensity(float(3200.+4800.*Thrust));
        }
    }
    else if (SuitGlow.IsValid() && SuitGlow->Intensity>0.f)
    {
        SuitGlow->SetIntensity(0.f);
    }

    StreetBursts.RemoveAll([T](const FStreetBurst& Event){return T-Event.Started>=1.12;});
    for (const auto& Event : StreetBursts)
    {
        const double Age=T-Event.Started;
        const FVector& Centre=Event.Centre;
        const double Flash=FMath::Max(0.,1.-Age/.31);
        Star(Centre,460.*Flash,Age*3.,Flash);
        // One low pressure wave and a delayed, camera-facing ring remain
        // legible both at street height and when seen from the air.
        for (int32 I=0;I<2;++I)
        {
            const double Phase=(Age-I*.082)/(I?.58:.74);
            if (Phase<0. || Phase>=1.) continue;
            const double Width=(I?770.:1270.)*(1.-FMath::Square(1.-Phase))+18.;
            FX[WaveFX].Emit(I?Face:FQuat::Identity,Centre,Width,Width,1.-Phase*Phase);
        }
        for (int32 K=0;K<42;++K)
        {
            const double Life=.54+.055*(K%11);
            if (Age>=Life) continue;
            const double Angle=K*2.39996+Event.Started;
            const double Speed=150.+51.*(K%8);
            const FVector VelocityFX(Speed*FMath::Cos(Angle),Speed*FMath::Sin(Angle),144.+47.*(K%12));
            const FVector At=Centre+VelocityFX*Age-FVector(0,0,490.*Age*Age);
            const double Fade=1.-Age/Life;
            Star(At,(20.+6.*(K%5))*(.38+.62*Fade),Angle+Age*4.,Fade);
        }
    }

    for (const auto& Unit : Crowd)
    {
        if (Unit.Person || FVector::DistSquared(Eye,Unit.Ground)>20000.*20000.) continue;
        // Realistic exhaust haze & subtle headlight/taillight glow on live nearby cars.
        if (Unit.Life>0 && FVector::DistSquared(Eye,Unit.Ground)<4800.*4800.)
        {
            const FRotator YawR(0,Unit.Yaw,0);
            if (!Unit.Parked && !Unit.Bike)
            {
                const FVector TailPipe=Unit.Ground+YawR.RotateVector(FVector(Unit.Half.X*0.52,-Unit.Half.Y-10.,26.));
                const double Ex=FMath::Fmod(T*1.45+Unit.Distance*.005,1.);
                const double ExSz=20.+Ex*46.;
                FX[SmokeFX].Emit(Face,TailPipe+YawR.RotateVector(FVector(0,-Ex*55.,Ex*22.)),ExSz,ExSz,FMath::Sin(PI*Ex)*.16);
            }
            // Extra headlight Star flashes removed so uploaded GLB cars show their clean natural PBR finish!
        }
        if (Unit.Life>=80 || (Unit.Life<=0 && T-Unit.FellAt>=5.)) continue;
        const FVector Hood=Unit.Ground+FRotator(0,Unit.Yaw,0).RotateVector(
            FVector(0,Unit.Half.Y*.52,Unit.Bike?65.:Unit.Half.Z));
        const double Strength=Unit.Life>0?1.:FMath::Clamp(5.-(T-Unit.FellAt),0.,1.);
        for (int32 K=0;K<4;++K)
        {
            const double Smoke=FMath::Fmod(T*.76+K*.25,1.);
            const FVector Plume=Hood+FVector(66.*Smoke,14.*FMath::Sin(K+T),68.+Smoke*219.);
            const double Size=72.+Smoke*122.;
            FX[SmokeFX].Emit(Face,Plume,Size,Size,Strength*FMath::Sin(PI*Smoke)*.59);
            if (Unit.Life<35)
            {
                const double Height=124.+41.*FMath::Sin(T*9.+K*2.);
                FX[FlameFX].Emit(Face,Hood+FVector(21.*K-32.,14.*FMath::Cos(K*3.),Height*.46),
                    64.+K*13.,Height,Strength*.85);
            }
        }
    }
    for (int32 I=0;I<EffectCount;++I) FX[I].Flush(EffectParts[I].Get());
}
