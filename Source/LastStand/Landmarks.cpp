#include "Harbor.h"
#include "MetroGrid.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

void AHarborPilot::BuildLandmarks(AActor* Host)
{
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Round=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Cone=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cone.Cone"));
    auto* Ball=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* Tint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CityTint.CityTint"));
    auto* Glow=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/CityGlow.CityGlow"));
    auto* Windows=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Tenement.Tenement"));
    auto* Rock=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/RidgeStone.RidgeStone"));
    auto Pool=[&](UStaticMesh* Shape,FLinearColor Color,bool Solid=false,UMaterialInterface* Surface=nullptr)
    {
        auto* Group=NewObject<UInstancedStaticMeshComponent>(Host);
        Group->SetMobility(EComponentMobility::Movable);
        Group->SetCanEverAffectNavigation(false);
        Group->SetStaticMesh(Shape);
        if (Solid) Group->SetCollisionProfileName(TEXT("BlockAll"));
        Group->SetCollisionEnabled(Solid?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
        Group->SetCastShadow(Solid);
        Group->SetMaterial(0,Surface?Surface:Tint);
        Group->RegisterComponent();
        if (auto* Mat=Group->CreateDynamicMaterialInstance(0)) Mat->SetVectorParameterValue(TEXT("Color"),Color);
        return Group;
    };
    auto* Concrete=Pool(Cube,{.33f,.35f,.39f},true);
    auto* Steel=Pool(Cube,{.05f,.09f,.13f},true);
    auto* Glass=Pool(Cube,FLinearColor::White,true,Windows);
    auto* Copper=Pool(Cone,{.07f,.42f,.32f});
    auto* Crown=Pool(Round,{.09f,.27f,.25f},true);

    auto* Ice=Pool(Cube,{.26f,1.7f,2.6f},false,Glow);
    auto* Amber=Pool(Ball,{4.f,1.42f,.23f},false,Glow);
    auto* Strip=Pool(Cube,{.91f,.87f,.72f});
    auto* Runway=Pool(Cube,{.042f,.051f,.06f});
    auto* Hull=Pool(Ball,{.71f,.76f,.81f});
    auto* Cargo=Pool(Cube,{.58f,.12f,.043f},true);
    auto Put=[](UInstancedStaticMeshComponent* Group,double X,double Y,double Alt,
                double W,double D,double H,double Yaw=0.)
    {
        Group->AddInstance(FTransform(FRotator(0,Yaw,0),FVector(X,Y,Alt-2020.),FVector(W,D,H)*.01),true);
    };

    // One continuous collision surface for the ridgeline, with the same height function for trees.
    auto* Mountain=NewObject<UProceduralMeshComponent>(Host);
    Mountain->SetCollisionProfileName(TEXT("BlockAll"));
    Mountain->SetCanEverAffectNavigation(false);
    Mountain->RegisterComponent();
    TArray<FVector> Points,Normals;
    TArray<int32> Faces;
    constexpr int32 NX=260, NY=58;
    for(int32 Y=0;Y<=NY;++Y)
    for(int32 X=0;X<=NX;++X)
    {
        const double U=ZoneSix::Left+800.*X, V=204000.+46000.*Y/NY;
        Points.Emplace(U,V,ZoneSix::Ridge(U,V)-2020.);
        Normals.Add(FVector(ZoneSix::Ridge(U-400,V)-ZoneSix::Ridge(U+400,V),
                            ZoneSix::Ridge(U,V-400)-ZoneSix::Ridge(U,V+400),800).GetSafeNormal());
        const int32 I=Y*(NX+1)+X;
        if (X<NX && Y<NY) Faces.Append({I,I+NX+1,I+1,I+1,I+NX+1,I+NX+2});
    }
    Mountain->CreateMeshSection_LinearColor(0,Points,Faces,Normals,TArray<FVector2D>(),TArray<FLinearColor>(),TArray<FProcMeshTangent>(),true);
    if (Rock) Mountain->SetMaterial(0,Rock);
    // Road distances are signed so interpolation preserves both centre lines.
    auto* Hills=NewObject<UProceduralMeshComponent>(Host);
    Hills->SetCollisionProfileName(TEXT("BlockAll"));
    Hills->SetCanEverAffectNavigation(false);
    Hills->RegisterComponent();
    Points.Reset(); Faces.Reset(); Normals.Reset();
    TArray<FVector2D> RoadUV;
    constexpr int32 Cells=320;
    for(int32 J=0;J<=Cells;++J)
    for(int32 I=0;I<=Cells;++I)
    {
        const double X=GrandPark::Left+GrandPark::Span*I/Cells;
        const double Y=GrandPark::South+GrandPark::Span*J/Cells;
        Points.Emplace(X,Y,GrandPark::Height(X,Y)-2020.);
        RoadUV.Emplace(X-GrandPark::AlongX(Y),Y-GrandPark::AlongY(X));
        Normals.Add(FVector(GrandPark::Height(X-100,Y)-GrandPark::Height(X+100,Y),
                            GrandPark::Height(X,Y-100)-GrandPark::Height(X,Y+100),200.).GetSafeNormal());
        const int32 K=J*(Cells+1)+I;
        if (I<Cells && J<Cells) Faces.Append({K,K+Cells+1,K+1,K+1,K+Cells+1,K+Cells+2});
    }
    Hills->CreateMeshSection_LinearColor(0,Points,Faces,Normals,RoadUV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),true);
    Hills->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Parkland.Parkland")));
    // Liberty Island, stepped plinth, copper figure and torch.
    Put(Crown,151000,-202000,0,17200,13700,430);
    for(int32 I=0;I<5;++I)
        Put(Concrete,151000,-202000,450+460*I,5100-620*I,5100-620*I,470,45);
    Put(Copper,151000,-202000,4250,2710,2280,4900);
    Put(Crown,151000,-202000,5630,1110,940,1650);
    Put(Crown,151000,-202000,6820,806,806,880);
    for(int32 I=0;I<7;++I)
        Put(Copper,151000+558*FMath::Cos(I*.8976),-202000+558*FMath::Sin(I*.8976),7250,195,195,720);
    Put(Crown,150180,-202000,7030,345,345,3460);
    Put(Amber,150180,-202000,8930,472,472,815);
    // Port cranes and cargo piers, clear of the bridge approaches.
    for(int32 I=0;I<8;++I)
    {
        const double Y=(MetroGrid::Cross(-I-1)+MetroGrid::Cross(-I))*.5;
        Put(Concrete,127000,Y,0,8700,2650,100);
        Put(Steel,125700,Y,2350,320,350,4600);
        Put(Cargo,127200,Y,4520,6700,298,292);
        Put(Steel,129900,Y,3550,45,45,1880);
        for(int32 K=0;K<5;++K)
            Put(K%2?Cargo:Steel,126600+K*705,Y+620,212,657,300,330);
        Put(Glass,115000,Y,770,7100,3800,1540);
    }
    // Runway edge lights and piano keys. Keep traffic outside the airfield.
    for(double X : {264000.,302000.})
    {
        Put(Runway,X,-150000,6,6100,103000,10);
        for(int32 K=-48;K<=48;++K)
        {
            Put(Strip,X,-150000+K*1030,13,45,460,2);
            for(double S : {-1.,1.}) Put(Amber,X+S*3010,-150000+K*1030,26,67,67,44);
        }
        for(int32 K=-7;K<=7;++K)
            for(double S : {-1.,1.}) Put(Strip,X+K*314,-150000+S*48100,12,148,2380,2);
    }
    Put(Glass,234000,-150000,1320,9400,72100,2640);
    Put(Crown,244000,-108000,4550,1730,1730,9100);
    Put(Glass,244000,-108000,9230,4110,4110,1600);
    for(int32 K=0;K<9;++K)
    {
        const double Y=-181000+K*7800;
        Put(Concrete,241000,Y,450,5710,750,830);
        Put(Hull,247000,Y,770,6640,657,680);
        Put(Strip,246500,Y,750,1190,6050,105);
        Put(Strip,244660,Y,1190,910,148,990);
        for(double S : {-1.,1.}) Put(Hull,246800,Y+S*1350,480,1080,407,410);
    }
    // Launch platforms and vertical orbital vehicles.
    for(int32 K=0;K<3;++K)
    {
        const double X=205000+K*34500, Y=K==0?111000.:(K==1?129000.:172500.);
        Put(Crown,X,Y,120,16400,16400,240);
        Put(Crown,X,Y,6100,2370,2370,11800);
        Put(Copper,X,Y,13700,2370,2370,3400);
        Put(Steel,X-3300,Y,6100,1450,1100,12200);
        for(int32 Level=0;Level<5;++Level) Put(Ice,X-2220,Y,1900+Level*2200,2580,216,128);
    }
    for(int32 I=0;I<6;++I)
    {
        const double X=186000+I*18000;
        Put(Glass,X,-36500,1330,9200,4400,2660);
        Put(Ice,X,-34100,2210,9260,76,122);
    }
    // Central plaza, monument and flanking towers.
    for(double S : {-1.,1.})
    for(int32 I=0;I<3;++I)
    {
        const double X=228000+S*(19500+I*1530), Y=5300+I*16300, H=32500.-5310*I;
        Put(Glass,X,Y,H*.5,8630,7100,H);
        Put(Steel,X,Y,H+1690,5210,4580,3380);
        Put(Ice,X-S*4340,Y,H*.5,76,370,H);
        Put(Ice,X,Y,H+5100,165,165,3480);
    }
    Put(Crown,228000,23500,625,13000,13000,1250);
    for(int32 I=0;I<8;++I) Put(Steel,228000,23500,1800+I*1100,5100-535*I,5100-535*I,1100,45);
    Put(Amber,228000,23500,11300,1960,1960,1960);
    for(int32 I=-24;I<=24;++I)
    {
        Put(Steel,411000,I*10000,4650,1170,10000,9300);
        Put(Ice,410390,I*10000,8690,130,10000,110);
    }
}
