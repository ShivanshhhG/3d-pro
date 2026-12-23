#include "Harbor.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "DrawDebugHelpers.h"
#include <initializer_list>

namespace
{
// Cross sections from bottom to top in joint-local centimetres.
struct Slice { double Z,X,Y,Shift=0; };
using Rings = std::initializer_list<Slice>;
}

void AHarborPilot::MakeSuit()
{
    auto Joint = [this](USceneComponent* Parent,FVector Offset)
    {
        auto* J=NewObject<USceneComponent>(this);
        J->SetupAttachment(Parent);
        J->SetRelativeLocation(Offset);
        J->RegisterComponent();
        return J;
    };
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    const FLinearColor Wine(.43f,.012f,.035f), Ember(.95f,.052f,.017f), Ink(.025f,.034f,.064f),
        Silver(.46f,.58f,.68f), Arc(.03f,1.f,.95f);
    auto Shell = [this,Base](USceneComponent* Parent,FVector Offset,FLinearColor Tint,Rings Profile)
    {
        auto* Piece=NewObject<UProceduralMeshComponent>(this);
        Piece->SetupAttachment(Parent);
        Piece->SetRelativeLocation(Offset);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetCanEverAffectNavigation(false);
        Piece->RegisterComponent();
        TArray<FVector> Vertices,Normals;
        TArray<int32> Indices;
        TArray<FVector2D> UV;
        TArray<FProcMeshTangent> Tangents;
        TArray<FLinearColor> Colors;
        auto Face = [&](FVector A,FVector B,FVector C,FVector D)
        {
            const FVector N=FVector::CrossProduct(B-A,C-A).GetSafeNormal();
            const int32 I=Vertices.Num();
            for (const FVector& V : {A,B,C,D})
            {
                Vertices.Add(V);
                Normals.Add(N);
                Tangents.Emplace((B-A).GetSafeNormal(),false);
            }
            Indices.Append({I,I+2,I+1});
            if (!C.Equals(D)) Indices.Append({I,I+3,I+2});
        };
        constexpr int32 Count=12;
        auto Point = [](Slice Ring,int32 K)
        {
            const double T=(K+.5)*2.*PI/Count;
            return FVector(Ring.Shift+Ring.X*FMath::Cos(T),Ring.Y*FMath::Sin(T),Ring.Z);
        };
        for (int32 K=0;K<Count;++K)
        {
            for (auto It=Profile.begin()+1;It!=Profile.end();++It)
                Face(Point(It[-1],K),Point(It[-1],K+1),Point(*It,K+1),Point(*It,K));
            for (int32 End : {0,1})
            {
                const Slice Cap=End ? Profile.end()[-1] : *Profile.begin();
                const FVector Center(Cap.Shift,0,Cap.Z);
                Face(Point(Cap,K+1-End),Point(Cap,K+End),Center,Center);
            }
        }
        Piece->CreateMeshSection_LinearColor(0,Vertices,Indices,Normals,UV,Colors,Tangents,false);
        if (Base)
        {
            auto* Paint=UMaterialInstanceDynamic::Create(Base,Piece);
            Paint->SetVectorParameterValue(TEXT("Color"),Tint);
            Piece->SetMaterial(0,Paint);
        }
    };
    const FVector O=FVector::ZeroVector;
    Spine=Joint(GetRootComponent(),{0,0,-6});
    Shell(Spine,O,Ink,{{-10,10,14},{0,13,17},{17,10,14},{43,14,23},{55,9,12}});
    for(int32 K=0;K<3;++K)
        Shell(Spine,{0,0,5.+7*K},K==0?Silver:Wine,{{-4,12,15},{1,13,16},{3,12,17}});
    Shell(Spine,O,Wine,{{21,12,16},{34,16,23},{46,16,24},{52,12,17}});
    Shell(Spine,O,Ember,{{32,16,21},{42,18,25},{50,15,21},{53,10,16}});
    Shell(Spine,{-15,0,0},Ink,{{18,2,3},{37,6,11},{50,4,9}});
    Shell(Spine,{-21,0,0},Arc,{{26,1,1},{42,1,4},{46,1,2}});
    Shell(Spine,O,Silver,{{52,8,12},{56,9,11}});
    HeadJoint=Joint(Spine,{0,0,55});
    Shell(HeadJoint,O,Wine,{{0,8,8,2},{7,13,11,1},{19,12,12},{24,10,10},{26,6,7}});
    Shell(HeadJoint,{3,0,0},Ink,{{7,11,11},{13,12,12},{17,11,12}});
    Shell(HeadJoint,{5,0,0},Arc,{{11,11,11},{13,11,11}});
    Shell(HeadJoint,O,Ember,{{17,13,12},{23,11,11},{26,7,8}});
    for(int32 I=0;I<2;++I)
    {
        const double S=2.*I-1.;
        Shell(Spine,{-13,S*12,0},Silver,{{23,3,2},{42,7,6},{51,4,4}});
        Shell(Spine,{-18,S*12,0},Wine,{{27,3,2},{44,6,6},{51,3,4}});
        Shell(Spine,{-24,S*12,0},Arc,{{34,1,1},{45,1,2}});
        Arms[I]=Joint(Spine,{0,S*26,43});
        Shell(Arms[I],O,Ink,{{-32,6,6},{-10,8,8},{5,7,7}});
        Shell(Arms[I],O,Ember,{{-12,10,10},{0,12,11},{7,9,8},{9,6,5}});
        Shell(Arms[I],O,Wine,{{-25,7,7},{-15,9,9}});
        Elbows[I]=Joint(Arms[I],{0,0,-31});
        Shell(Elbows[I],O,Silver,{{-24,5,5},{-5,8,8},{1,6,6}});
        Shell(Elbows[I],O,Wine,{{-21,6,6},{-9,9,8},{-4,8,8}});
        Palms[I]=Joint(Elbows[I],{0,0,-24});
        Shell(Palms[I],O,Ink,{{-12,4,4},{-8,6,5},{1,5,5}});
        Hips[I]=Joint(Spine,{0,S*10,-5});
        Shell(Hips[I],O,Ink,{{-37,6,7},{-9,10,9},{1,8,8}});
        Shell(Hips[I],O,Wine,{{-30,8,7},{-12,11,10},{-5,10,9}});
        Knees[I]=Joint(Hips[I],{0,0,-36});
        Shell(Knees[I],O,Silver,{{-33,6,6},{-7,8,8},{1,7,7}});
        Shell(Knees[I],O,Ember,{{-31,7,7},{-13,11,9,-2},{-4,9,8}});
        Boots[I]=Joint(Knees[I],{0,0,-33});
        Shell(Boots[I],O,Wine,{{-7,15,8,5},{-3,15,8,5},{4,8,7}});
        Shell(Boots[I],O,Arc,{{-8,6,5},{-7,7,6}});
    }
}

void AHarborPilot::PoseSuit(float Dt)
{
    if (!Spine) return;
    const FVector Local=GetActorTransform().InverseTransformVectorNoScale(GetVelocity());
    const bool Flying=GetCharacterMovement()->IsFlying();
    const float Pace=FMath::Clamp(float(Local.Size2D()/430.),0.f,1.f);
    Gait+=Dt*(6.f+Pace*6.f);
    Stride=FMath::FInterpTo(Stride,GetCharacterMovement()->IsMovingOnGround()?Pace:0.f,Dt,12.f);
    Lean=FMath::FInterpTo(Lean,Flying?FMath::Clamp(float(Local.X/1450.),0.f,1.f):0.f,Dt,5.f);
    Spine->SetRelativeLocation(FVector(0,0,-6+Stride*(2*FMath::Abs(FMath::Sin(Gait))-2)));
    Spine->SetRelativeRotation(FRotator(-68*Lean-7*Stride,0,Flying?Local.Y*.009:0));
    HeadJoint->SetRelativeRotation(FRotator(54*Lean,0,0));
    for(int32 I=0;I<2;++I)
    {
        const float S=2*I-1;
        const float Swing=S*Stride*FMath::Sin(Gait);
        const bool Firing=I==1 && Cooldown>.06f;
        Arms[I]->SetRelativeRotation(FRotator(Firing?80+68*Lean:-32*Swing-9,0,-S*(Flying?26:9)));
        Elbows[I]->SetRelativeRotation(FRotator(Firing?10:14+Stride*30,0,0));
        Hips[I]->SetRelativeRotation(FRotator(37*Swing+9*Stride+S*Lean*5,0,-S*3));
        Knees[I]->SetRelativeRotation(FRotator(-FMath::Max(0.f,43*Swing)-6*Lean,0,0));
        Boots[I]->SetRelativeRotation(FRotator(-24*Lean,0,0));
        if (Flying)
        {
            const FVector Jet=Boots[I]->GetComponentLocation();
            const FVector End=Jet-Boots[I]->GetUpVector()*(38+58*Lean);
            DrawDebugLine(GetWorld(),Jet,End,FColor::Cyan,false,0,0,7);
            DrawDebugLine(GetWorld(),Jet,(Jet+End)*.5,FColor::White,false,0,0,4);
        }
    }
}
