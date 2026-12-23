#include "Harbor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
enum EStreetPart { Asphalt, Ivory, Ochre, Cherry, Denim, Rubber, Skin, Coat, Pearl, Tail, Silk, ShellBlack, Pulse, CountParts };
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
    auto* Lamp=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Lamp.Lamp"));
    auto* Alloy=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Alloy.Alloy"));
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Ball=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Tube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto Pool=[&](UStaticMesh* Mesh,FLinearColor Tint,UMaterialInterface* Finish)
    {
        auto* Parts=NewObject<UInstancedStaticMeshComponent>(Host);
        Parts->SetMobility(EComponentMobility::Movable);
        Parts->SetStaticMesh(Mesh);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts->SetCanEverAffectNavigation(false);
        Parts->SetCastShadow(Finish!=Lamp);
        Parts->RegisterComponent();
        if (Finish) Parts->SetMaterial(0,Finish);
        if (auto* Paint=Parts->CreateDynamicMaterialInstance(0))
            Paint->SetVectorParameterValue(TEXT("Color"),Tint);
        return Parts;
    };
    const FLinearColor Colors[]={
        {.012f,.025f,.04f},{.8f,.83f,.88f},{1.f,.43f,.025f},{.65f,.02f,.03f},{.04f,.16f,.28f},
        {.011f,.014f,.018f},{.65f,.32f,.18f},{.14f,.24f,.35f},{4.f,3.6f,2.4f},{3.f,.015f,.006f},
        {.31f,.49f,.55f},{.016f,.012f,.03f},{.04f,2.2f,1.1f}};
    static_assert(UE_ARRAY_COUNT(Colors)==CountParts);
    for(int32 I=0;I<CountParts;++I)
        StreetParts.Emplace(Pool(I==Rubber?Tube:(I==Skin||I==Coat||I==ShellBlack?Ball:Cube),
            Colors[I],I==Pearl||I==Tail||I==Pulse?Lamp:Alloy));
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
            Add(Curb,{X+S*343,0,Road+5},{142,27700,10});
            Add(Stripe,{X+S*257,0,Road+2},{7,27600,2});
            for(int32 J=-6;J<=6;++J)
            {
                const FVector Base(X+S*283,J*2100.,Road);
                Add(Curb,Base+FVector(0,0,220),{8,8,440});
                Add(Light,Base+FVector(-S*40,0,442),{90,18,7});
                for(int32 Z=0;Z<4;++Z)
                    Add(Stripe,Base+FVector(-S*283,530.*Z,2),{9,178,2});
            }
        }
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
    if (StreetParts.Num()!=CountParts || StreetStep<.033f) return;
    StreetStep=0;
    const double T=StreetClock;
    TArray<FTransform> Frames[CountParts];
    for(double X : Streets)
    for(double Sign : {-1.,1.})
    {
        for(int32 J=0; J<11; ++J)
        {
            const bool Bike=J%4==1;
            const double Y=Sign*(FMath::Fmod(T*760.+J*2390.+X+26000.,26300.)-13150.);
            const FVector P(X+Sign*132,Y,Road);
            auto Place=[&](int32 Type,double Across,double Along,double Up,FVector Size, double Tilt=0.)
            {
                Frames[Type].Emplace(FRotator(0,0,Tilt),P+FVector(Across,Sign*Along,Up),Size*.01);
            };
            const int32 Paint=Ivory+J%4;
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
        for(int32 J=0; J<18; ++J)
        {
            const double Walk=T*(95.+J%4*15);
            const FVector P(X+Sign*(325+J%3*25),Sign*(FMath::Fmod(Walk+J*1470.+X+26000.,26500.)-13250.),Road+10);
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
    // The tower scans travel upward in opposing waves over the street grid.
    for(int32 I=-4;I<=12;++I)
    {
        if (I==3||I==4) continue;
        for(double S : {-1.,1.})
        {
            const double Height=FMath::Fmod(T*257.+(I+5)*315.+S*70,1590.);
            Frames[Pulse].Emplace(FQuat::Identity,FVector(I*2000.,S*2100.,Road+460+Height),
                FVector(11.65,16.8,.068));
        }
    }
    for(int32 I=0; I<CountParts; ++I)
    {
        auto* Pool=StreetParts[I].Get();
        if (!Pool || Frames[I].IsEmpty()) continue;
        if (Pool->GetInstanceCount()==0) Pool->AddInstances(Frames[I],false,true);
        else Pool->BatchUpdateInstancesTransforms(0,Frames[I],true,true,true);
    }
}
