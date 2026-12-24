#include "Harbor.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "DrawDebugHelpers.h"
#include <initializer_list>
#include "Engine/World.h"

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
    if (auto* IronMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/HarborGenerated/IronMan/IRON/StaticMeshes/IRON.IRON")))
    {
        Spine = Joint(GetRootComponent(), {0, 0, 1});
        auto* Body = NewObject<UStaticMeshComponent>(this);
        Body->SetupAttachment(Spine);
        Body->SetStaticMesh(IronMesh);
        Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Body->SetCanEverAffectNavigation(false);
        // Disable 605k-vert dynamic shadow pass; use a lightweight hidden capsule proxy below.
        Body->SetCastShadow(false);
        const FBox Bounds = IronMesh->GetBoundingBox();
        const FVector Size = Bounds.GetSize();
        const double Height = FMath::Max(Size.Z, 1.0);
        const double Scale = 174.0 / Height;
        const FVector Center = Bounds.GetCenter();
        // Orient the imported GLB upright and facing +X with feet resting at capsule base (Z = -88).
        const double YawOffset = Size.X > Size.Y ? -90.0 : 0.0;
        const FRotator MeshRot(0.0, YawOffset, 0.0);
        const FVector Offset = MeshRot.RotateVector(FVector(-Center.X, -Center.Y, -Bounds.Min.Z) * Scale) + FVector(0.0, 0.0, -88.0);
        Body->SetRelativeLocationAndRotation(Offset, MeshRot);
        Body->SetRelativeScale3D(FVector(Scale));
        Body->RegisterComponent();
        if (UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
        {
            auto* ShadowProxy = NewObject<UStaticMeshComponent>(this);
            ShadowProxy->SetupAttachment(Spine);
            ShadowProxy->SetStaticMesh(Cyl);
            ShadowProxy->SetRelativeLocation(FVector(0.0, 0.0, -4.0));
            ShadowProxy->SetRelativeScale3D(FVector(0.46, 0.34, 1.65));
            ShadowProxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            ShadowProxy->SetCanEverAffectNavigation(false);
            ShadowProxy->SetHiddenInGame(true);
            ShadowProxy->SetCastShadow(true);
            ShadowProxy->SetCastHiddenShadow(true);
            ShadowProxy->RegisterComponent();
        }
        // Anchor both palm and boot sockets tightly behind the gauntlets/boots.
        Palms[0] = Joint(Spine, {-2, -24, 8});
        Palms[1] = Joint(Spine, {26, 20, 14});
        Boots[0] = Joint(Spine, {-4, -11, -82});
        Boots[1] = Joint(Spine, {-4, 11, -82});
        return;
    }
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
        // Share normals across adjacent facets but retain bevels and panel seams.
        const int32 Step=4*(int32(Profile.size())+1);
        for(int32 K=0;K<Count;++K)
        {
            for(int32 Row=0;Row<int32(Profile.size())-1;++Row)
            {
                const int32 Left=K*Step+Row*4;
                const int32 Right=((K+1)%Count)*Step+Row*4;
                for(int32 Corner : {0,3})
                {
                    const int32 A=Left+(Corner==0?1:2), B=Right+Corner;
                    const FVector Smooth=(Normals[A]+Normals[B]).GetSafeNormal();
                    Normals[A]=Normals[B]=Smooth;
                }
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
    Spine=Joint(GetRootComponent(),{0,0,1});
    Shell(Spine,O,Ink,{{-10,10,14},{0,12,16},{17,10,12},{43,13,20},{55,8,10}});
    Shell(Spine,O,Wine,{{-12,9,12},{-3,13,17},{4,12,15}});
    for(int32 K=0;K<4;++K)
    {
        const double W=12.4+K*1.25;
        Shell(Spine,{0,0,6.+6*K},Wine,{{-4,11,W-1},{0,12,W},{2,12.7,W+.6},{3,11,W}});
    }
    Shell(Spine,O,Wine,{{19,11,14},{25,13,17},{29,14,19},{43,15,22},{49,13,19},{52,11,15}});
    Shell(Spine,O,Ember,{{28,13,15},{32,16,19},{37,17,21.5},{41,17,22},{45,16,22},{49,13,18},{51,11,12}});
    Shell(Spine,O,Ink,{{50,9,10},{55,8,9}});
    Shell(Spine,O,Wine,{{51,8,9},{56,8,8},{59,7,7}});
    for (double Side : {-1.,1.})
    {
        auto* Chest=Joint(Spine,{9,Side*9.4,39});
        Chest->SetRelativeRotation(FRotator(0,0,-Side*18));
        Shell(Chest,O,Ember,{{-9,3,5},{-6,6,8},{0,8,10},{5,7,10},{8,3,6}});
        auto* Trap=Joint(Spine,{-2,Side*12,49});
        Trap->SetRelativeRotation(FRotator(0,0,Side*21));
        Shell(Trap,O,Wine,{{-5,9,12},{1,9,11},{4,5,9}});
    }
    // Inverted trapezoid chest aperture and raised steel surround.
    Shell(Spine,{16,0,0},Silver,{{33,1,2},{41,2,6},{43,1,5}});
    Shell(Spine,{17.7,0,0},Arc,{{34,.6,1.8},{41,.8,5.1},{42,.6,4.5}});
    Shell(Spine,{-14,0,0},Ink,{{25,1,2},{40,4,7},{48,2,5}});
    for(int32 K=0; K<4; ++K)
        Shell(Spine,{-17,0,29.+K*4},Wine,{{0,1,2},{2,2,4},{3,1,4}});
    HeadJoint=Joint(Spine,{0,0,55});
    Shell(HeadJoint,O,Wine,{{1,6,6,1},{4,8,7.4},{9,9.6,8.7},{15,9.8,8.5},{18,9.1,8},{20,7.9,7},{21.4,5.4,5},{22,2,2}});
    // The photographed faceplate is bilateral. Coordinates run from the
    // centre seam to the temple. Each strip follows the brow and cheek breaks.
    auto Panel = [this,Base,Lamp](USceneComponent* Parent,FLinearColor Tint,
        std::initializer_list<FVector> Lower,std::initializer_list<FVector> Upper)
    {
        check(Lower.size()==Upper.size());
        auto* Part=NewObject<UProceduralMeshComponent>(this);
        Part->SetupAttachment(Parent);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->RegisterComponent();
        TArray<FVector> V,N;
        TArray<int32> Tri;
        for(double Side : {-1.,1.})
        {
            auto Mirror=[Side](FVector P){ P.Y*=Side; return P; };
            for(int32 K=1;K<int32(Lower.size());++K)
            {
                const FVector A=Mirror(Lower.begin()[K-1]),B=Mirror(Lower.begin()[K]);
                const FVector C=Mirror(Upper.begin()[K]),D=Mirror(Upper.begin()[K-1]);
                const FVector Normal=(FVector::CrossProduct(B-A,D-A)*Side).GetSafeNormal();
                const int32 J=V.Num();
                for (const FVector& P : {A,B,C,D}) { V.Add(P); N.Add(Normal); }
                if (Side>0) Tri.Append({J,J+2,J+1,J,J+3,J+2});
                else Tri.Append({J,J+1,J+2,J,J+2,J+3});
            }
        }
        Part->CreateMeshSection_LinearColor(0,V,Tri,N,TArray<FVector2D>(),TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
        if (Base)
        {
            auto* Paint=UMaterialInstanceDynamic::Create((Lamp && Tint.B>2.f)?Lamp:Base,Part);
            Paint->SetVectorParameterValue(TEXT("Color"),Tint);
            Part->SetMaterial(0,Paint);
        }
    };
    // Crown cutout, bevel, recessed eye channels, cheek facets and separate jaw.
    Panel(HeadJoint,Gold,{{11,0,11.3},{11,1.4,11.4},{9.5,5.8,11.8},{6,7.7,12.7}},
        {{10.2,0,15.3},{10,1.4,15.6},{7.1,5.8,19.8},{4.5,7.7,17}});
    Panel(HeadJoint,Ink,{{11.1,0,10.7},{11,1.4,10},{9.3,5.8,10.3},{5.8,7.7,11}},
        {{11,0,11.3},{11,1.4,11.4},{9.5,5.8,11.8},{6,7.7,12.7}});
    Panel(HeadJoint,Arc,{{11.2,1.5,10.55},{9.8,5.7,10.8},{8.4,6.5,11.4}},
        {{11.2,1.5,11.1},{9.8,5.7,11.55},{8.4,6.5,11.8}});
    Panel(HeadJoint,Gold,{{10,0,4.1},{10,2.8,4.1},{8.6,4.3,3.4},{5,7.3,7}},
        {{11.1,0,10.7},{11,1.4,10},{9.3,5.8,10.3},{5.8,7.7,11}});
    Panel(HeadJoint,Ink,{{9.9,0,3.7},{9.9,2.9,3.7},{8.5,4.3,3}},
        {{10,0,4.1},{10,2.8,4.1},{8.6,4.3,3.4}});
    Panel(HeadJoint,Gold,{{9,0,1},{9,2.9,1},{7.9,4.1,1.8}},
        {{9.9,0,3.7},{9.9,2.9,3.7},{8.5,4.3,3}});
    for(int32 I=0;I<2;++I)
    {
        const double S=2.*I-1.;
        Shell(HeadJoint,{0,S*8.2,0},Silver,{{7,2,1},{10,4,1},{14,3,1}});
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
        Shell(Spine,{0,S*13,0},Gold,{{5,3,1},{13,4,1},{21,6,2},{29,3,1}});
        Arms[I]=Joint(Spine,{0,S*22.5,42});
        Shell(Arms[I],O,Ink,{{-32,5,5},{-10,6,6},{5,6,6}});
        Shell(Arms[I],O,Gold,{{-29,5.3,5},{-23,6.5,5.8,1},{-17,8,6.6,1},{-13,7.7,6.4},{-7,6,6}});
        Shell(Arms[I],O,Silver,{{-10,7.8,7},{-4,9.7,8.6},{2,9,8.5},{6,7,6},{8,4,3}});
        Shell(Arms[I],O,Gold,{{-10,7.9,7.4},{-7,9.4,8.5},{-3,10,9},{0,9.9,8.9},{3,9.3,8.1},{6,7.7,6.9},{8,5,4}});
        Shell(Arms[I],O,Wine,{{4,9,8},{6,8,7},{7.5,6,5},{8.4,4,3},{8.6,2,1}});
        Elbows[I]=Joint(Arms[I],{0,0,-32});
        Shell(Elbows[I],O,Ink,{{-24,5,5},{-5,7,6},{1,6,6}});
        Shell(Elbows[I],O,Wine,{{-23,5,4.6},{-19,5.8,5.2},{-11,7.8,6.7},{-6,8,7},{-3,7,6.5},{-1,6,6}});
        Shell(Elbows[I],{-4,0,0},Ember,{{-18,2,2},{-8,5,6},{-2,3,4}});
        Shell(Elbows[I],O,Gold,{{-22,5.5,5.5},{-21,6,6}});
        Palms[I]=Joint(Elbows[I],{0,0,-24});
        Shell(Palms[I],O,Wine,{{-11,4,3},{-8,6,4},{-3,6,4},{1,4,4}});
        for(int32 Digit=0;Digit<4;++Digit)
            Shell(Palms[I],{-3.+Digit*2,S*1,0},Ink,{{-13,1,1.3},{-9,1.2,3}});
        Hips[I]=Joint(Spine,{0,S*9.3,-5});
        Shell(Hips[I],O,Ink,{{-41,6,6},{-9,9,8},{1,8,8}});
        Shell(Hips[I],O,Gold,{{-37,6,5.7},{-32,7.7,6.7},{-26,9,7.4,1},{-18,10,8.4,1},{-14,10,8.7},{-7,10,9},{-4,9,8}});
        Shell(Hips[I],{-6,S*3,0},Silver,{{-21,1,1},{-15,3,2},{-8,3,3}});
        Shell(Hips[I],{-8,S*3,0},Wine,{{-19,1,1},{-14,3,3},{-8,3,3}});
        Shell(Hips[I],{0,S*5,0},Wine,{{-25,4,2},{-11,9,5},{-5,9,5},{1,6,4}});
        Shell(Hips[I],O,Wine,{{-10,10,9},{-5,11,9.5},{1,9,8}});
        Knees[I]=Joint(Hips[I],{0,0,-40});
        Shell(Knees[I],O,Ink,{{-37,5,5},{-7,8,7},{1,7,7}});
        Shell(Knees[I],{5,0,0},Wine,{{-10,4,4},{-4,6,6},{1,6.7,7},{7,4,6},{9,2,4}});
        Shell(Knees[I],O,Wine,{{-35,5.8,5},{-28,5.9,5.3},{-24,6.5,5.9},{-19,8.4,7,-1},{-13,9,7.6,-1},{-7,9,8},{-4,8,7}});
        Shell(Knees[I],{-7,0,0},Ember,{{-25,1,1},{-13,5,5},{-8,3,4}});
        Boots[I]=Joint(Knees[I],{0,0,-36});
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
    const bool OnGround=GetCharacterMovement()->IsMovingOnGround();
    const float Speed2D=float(Local.Size2D());
    const float Pace=FMath::Clamp(Speed2D/430.f,0.f,1.f);
    const float RunBlend=OnGround?FMath::Clamp((Speed2D-420.f)/420.f,0.f,1.f):0.f;
    // Faster cadence while sprinting/running, calm steady stride while walking.
    Gait+=Dt*(5.5f+Pace*5.5f+RunBlend*5.0f);
    Stride=FMath::FInterpTo(Stride,OnGround?Pace:0.f,Dt,12.f);
    Lean=FMath::FInterpTo(Lean,Flying?FMath::Clamp(float(Local.X/1150.),0.f,1.f):0.f,Dt,5.5f);
    const float Time=GetWorld()->GetTimeSeconds();
    const float Breath=FMath::Sin(Time*2.3f);
    const float Sway=Stride*FMath::Sin(Gait);
    const float StepBounce=Stride*(4.2f+4.8f*RunBlend)*FMath::Abs(FMath::Sin(Gait));
    const float Hover=Flying?1.f-Lean:0.f;
    const float GroundBank=OnGround?FMath::Clamp(float(-Local.Y*.018f),-14.f,14.f):0.f;
    BankAngle=FMath::FInterpTo(BankAngle,Flying?FMath::Clamp(float(Local.Y*.022),-36.f,36.f):GroundBank,Dt,6.f);
    AimBlend=FMath::FInterpTo(AimBlend,bHeating?1.f:0.f,Dt,16.f);
    // Firing recoil and braced stance vibration.
    const float FireRecoil=AimBlend*(4.5f+1.4f*FMath::Sin(Time*52.f));
    const float FireTwist=AimBlend*(-11.f+1.2f*FMath::Cos(Time*47.f));
    const float Dive=Lean*(73.f-.42f*float(FRotator::NormalizeAxis(GetControlRotation().Pitch)));
    const float ForwardLean=Flying?Dive:(bSwimming?(12.f+26.f*Pace):(7.5f*Stride+12.f*RunBlend));
    const float RecoilShift=AimBlend*(-4.5f-0.8f*FMath::Sin(Time*52.f));
    const float SwimBob=bSwimming?(5.f*FMath::Sin(Time*2.8f)+Pace*3.f*FMath::Cos(Time*6.f)):0.f;
    Spine->SetRelativeLocation(FVector(RecoilShift,2.8f*Sway,1.f+.55f*Breath+Hover*3.2f*Breath+StepBounce+SwimBob-Stride*2.2f));
    Spine->SetRelativeRotation(FRotator(-ForwardLean+FireRecoil-1.5f,
        (8.f+5.f*RunBlend)*Sway+FireTwist,
        BankAngle+(3.5f+3.f*RunBlend)*Sway));
    // Shift palm sockets into firing vs. swept-back flight boost position for the static Iron Man mesh.
    if (!HeadJoint && Palms[0] && Palms[1])
    {
        const float HandBack=FMath::Lerp(0.f,-14.f,Lean);
        const float HandPitch=FMath::Lerp(0.f,8.f,AimBlend);
        Palms[0]->SetRelativeLocation(FVector(-2.f+HandBack-3.f*Sway,-24.f,8.f+4.f*RunBlend));
        Palms[1]->SetRelativeLocation(FVector(FMath::Lerp(-2.f+HandBack+3.f*Sway,28.f,AimBlend),
            FMath::Lerp(24.f,18.f,AimBlend),
            8.f+HandPitch+4.f*RunBlend));
    }
    if (!HeadJoint) return;
    HeadJoint->SetRelativeRotation(FRotator(57*Lean+2+Breath-FireRecoil*.6f,-8*Sway-FireTwist*.5f,-BankAngle*.6));
    for(int32 I=0;I<2;++I)
    {
        const float S=2*I-1;
        const float Swing=S*Sway;
        const float FloatPose=Hover*(S*9+4*FMath::Sin(Time*2+S));
        const float Raise=I==1?AimBlend:0.f;
        const float ReachAngle=78.f+Dive+float(FRotator::NormalizeAxis(GetControlRotation().Pitch));
        Arms[I]->SetRelativeRotation(FRotator(FMath::Lerp(-34*Swing-11+Breath+FloatPose-10*Lean,ReachAngle,Raise),
            0,-S*(10+16*Hover+6*Lean)*(1-Raise)));
        Elbows[I]->SetRelativeRotation(FRotator(13+Stride*(1-Raise)*(28+11*S*FMath::Cos(Gait)),0,S*6));
        Hips[I]->SetRelativeRotation(FRotator(39*Swing+11*Stride+S*Lean*5+3+FloatPose+8*Hover,S*5,-S*3));
        const float Flex=Stride*FMath::Max(0.f,-S*FMath::Cos(Gait));
        Knees[I]->SetRelativeRotation(FRotator(-55*Flex-6*Lean-4-Hover*(20+S*11),0,0));
        Boots[I]->SetRelativeRotation(FRotator(-12*Lean-18*Flex-9*Swing,0,0));
    }
}
