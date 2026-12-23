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
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Alloy.Alloy"));
    if (!Base) Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    auto* Lamp=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/HarborGenerated/Lamp.Lamp"));
    const FLinearColor Wine(.37f,.009f,.023f), Ember(.68f,.016f,.03f), Ink(.021f,.024f,.032f),
        Gold(.97f,.53f,.17f), Silver(.42f,.49f,.57f), Arc(4.f,8.f,9.f);
    auto Shell = [this,Base,Lamp](USceneComponent* Parent,FVector Offset,FLinearColor Tint,Rings Profile)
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
        constexpr int32 Count=36;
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
            auto* Paint=UMaterialInstanceDynamic::Create((Lamp && Tint.B>2.f) ? Lamp : Base,Piece);
            Paint->SetVectorParameterValue(TEXT("Color"),Tint);
            Piece->SetMaterial(0,Paint);
        }
    };
    const FVector O=FVector::ZeroVector;
    Spine=Joint(GetRootComponent(),{0,0,-6});
    Shell(Spine,O,Ink,{{-10,10,14},{0,12,16},{17,10,13},{43,13,20},{55,8,10}});
    Shell(Spine,O,Wine,{{-12,9,12},{-3,13,17},{4,12,15}});
    for(int32 K=0;K<4;++K)
    {
        const double W=14.+K*.7;
        Shell(Spine,{0,0,6.+6*K},Wine,{{-4,11,W-1},{0,12,W},{2,12.7,W+.6},{3,11,W}});
    }
    Shell(Spine,O,Wine,{{24,12,16},{29,14,19},{43,15,22},{49,13,19},{52,11,15}});
    Shell(Spine,O,Ember,{{28,13,15},{32,16,19},{41,17,22},{45,16,22},{49,13,18},{51,11,12}});
    Shell(Spine,O,Ink,{{50,9,10},{55,8,9}});
    Shell(Spine,O,Wine,{{51,8,9},{56,8,8},{59,7,7}});
    // Inverted trapezoid chest aperture and raised steel surround.
    Shell(Spine,{16,0,0},Silver,{{33,1,2},{41,2,6},{43,1,5}});
    Shell(Spine,{17.7,0,0},Arc,{{34,.6,1.8},{41,.8,5.1},{42,.6,4.5}});
    Shell(Spine,{-14,0,0},Ink,{{25,1,2},{40,4,7},{48,2,5}});
    for(int32 K=0; K<4; ++K)
        Shell(Spine,{-17,0,29.+K*4},Wine,{{0,1,2},{2,2,4},{3,1,4}});
    HeadJoint=Joint(Spine,{0,0,55});
    Shell(HeadJoint,O,Wine,{{1,7,7,2},{6,10,9},{14,11,9.6},{19,10,9},{22,8,7},{23,5,5},{23.4,2,2}});
    Shell(HeadJoint,{7,0,0},Gold,{{1,3,4,1},{4,4,5,1},{8,5,7},{13,5,8.6},{18,4,8},{21,2,6}});
    Shell(HeadJoint,{8,0,0},Wine,{{16,3.9,1},{20,3,4.6},{22,1,5,-1}});
    Shell(HeadJoint,{11,0,0},Ink,{{3.9,1.3,4},{4.5,1.4,4}});
    for(int32 I=0;I<2;++I)
    {
        const double S=2.*I-1.;
        auto* Eye=Joint(HeadJoint,{11.45,3.9*S,11.5});
        Eye->SetRelativeRotation(FRotator(0,20*S,-9*S));
        Shell(Eye,O,Ink,{{-1,.5,3.5},{0,1,4},{1,.6,3.4}});
        Shell(Eye,{.82,0,0},Arc,{{-.48,.45,2.7},{.48,.4,3.2}});
        Shell(HeadJoint,{0,S*9,0},Silver,{{7,2,1},{10,4,1},{14,3,1}});
        // Scapular plates follow the taper of the back.
        Shell(Spine,{-11,S*10,0},Wine,{{26,2,2},{35,6,7},{44,6,9},{50,2,6}});
        Shell(Spine,{-15,S*10,0},Ember,{{33,2,3},{43,3,7},{49,1,4}});
        Shell(Spine,{-17,S*10,0},Gold,{{40,1,4},{41,1.5,5},{42,1,5}});
        Shell(Spine,{-16,S*11,0},Arc,{{45,.8,3},{46,1,3}});
        auto* Rib=Joint(Spine,{0,S*14,19});
        Rib->SetRelativeRotation(FRotator(0,0,-S*23));
        Shell(Rib,{-7,0,0},Ink,{{-12,2,1},{2,6,2},{14,5,2}});
        Shell(Rib,{-10,0,0},Silver,{{-9,1,1},{4,3,1.4},{11,2,1}});
        Shell(Rib,{9,0,0},Wine,{{-10,2,1},{5,5,2},{16,3,1}});
        Shell(Spine,{0,S*14,0},Gold,{{5,3,1},{17,6,2},{24,6,2},{29,3,1}});
        Arms[I]=Joint(Spine,{0,S*23,43});
        Shell(Arms[I],O,Ink,{{-32,5,5},{-10,6,6},{5,6,6}});
        Shell(Arms[I],O,Gold,{{-27,5.4,5},{-19,8,7},{-13,8,7},{-7,6,6}});
        Shell(Arms[I],O,Silver,{{-11,9,8},{0,11,10},{6,8,7},{8,5,4}});
        Shell(Arms[I],O,Gold,{{-10,9.5,8.6},{-3,11,10},{2,10.7,10},{6,9,8},{8,6,5}});
        Shell(Arms[I],O,Wine,{{4,10,9},{7,8,7},{9,5,4},{9.5,3,2}});
        Elbows[I]=Joint(Arms[I],{0,0,-31});
        Shell(Elbows[I],O,Silver,{{-24,5,5},{-5,7,6},{1,6,6}});
        Shell(Elbows[I],O,Wine,{{-23,5,5},{-19,6,6},{-9,8,7},{-4,8,7},{-1,6,6}});
        Shell(Elbows[I],{-4,0,0},Ember,{{-18,2,2},{-8,5,6},{-2,3,4}});
        Shell(Elbows[I],O,Gold,{{-22,5.5,5.5},{-21,6,6}});
        Palms[I]=Joint(Elbows[I],{0,0,-24});
        Shell(Palms[I],O,Wine,{{-11,4,3},{-8,6,4},{-3,6,4},{1,4,4}});
        for(int32 Digit=0;Digit<4;++Digit)
            Shell(Palms[I],{-3.+Digit*2,S*1,0},Ink,{{-13,1,1.3},{-9,1.2,3}});
        Hips[I]=Joint(Spine,{0,S*9,-5});
        Shell(Hips[I],O,Ink,{{-37,6,6},{-9,9,8},{1,8,8}});
        Shell(Hips[I],O,Gold,{{-31,7,6},{-24,8,7},{-14,10,8.7},{-7,10,9},{-4,9,8}});
        Shell(Hips[I],{-6,S*3,0},Silver,{{-30,2,1},{-18,4,2},{-8,3,3}});
        Shell(Hips[I],{-8,S*3,0},Wine,{{-26,2,1},{-15,3,2},{-8,3,3}});
        Shell(Hips[I],{0,S*5,0},Wine,{{-25,4,2},{-11,9,5},{-5,9,5},{1,6,4}});
        Shell(Hips[I],O,Wine,{{-10,10,9},{-5,11,9.5},{1,9,8}});
        Knees[I]=Joint(Hips[I],{0,0,-36});
        Shell(Knees[I],O,Ink,{{-33,6,6},{-7,8,7},{1,7,7}});
        Shell(Knees[I],{5,0,0},Wine,{{-8,4,5},{0,6,7},{6,4,6}});
        Shell(Knees[I],O,Wine,{{-33,6,5},{-25,7,6},{-14,10,8,-1},{-7,9,8},{-4,8,7}});
        Shell(Knees[I],{-7,0,0},Ember,{{-25,1,1},{-13,5,5},{-8,3,4}});
        Boots[I]=Joint(Knees[I],{0,0,-33});
        Shell(Boots[I],O,Ink,{{-8,14,7,5},{-6,15,7,5}});
        Shell(Boots[I],O,Wine,{{-6,15,7,5},{-3,14,7,5},{1,9,6,2},{5,7,6}});
        Shell(Boots[I],O,Arc,{{-8.3,5,4},{-8,6,5}});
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
        Arms[I]->SetRelativeRotation(FRotator(Firing?80+68*Lean:-32*Swing-9,0,-S*(Flying?26:14)));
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
