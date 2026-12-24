#include "Harbor.h"
#include "StreetContact.h"
#include "MetroGrid.h"
#include "Engine/World.h"
#include "CollisionShape.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"

void AHarborPilot::HurtStreet(int32 Id,float Amount,const FVector& Impulse)
{
    auto& Unit=Crowd[Id];
    if (Unit.Life<=0) return;
    Unit.Life=FMath::Max(0.f,Unit.Life-Amount);
    Unit.StopUntil=StreetClock+.38f;
    if (!Unit.Person) Unit.Parked=true;
    if (Unit.Person && !Impulse.IsNearlyZero())
    {
        Unit.KnockVel=Impulse;
        Unit.bKnockInit=false;
    }
    for (auto& Other:Crowd)
        if (Other.Person && FVector::DistSquared(Other.Ground,Unit.Ground)<1600.*1600.)
            Other.PanicUntil=StreetClock+5.f;
    if (Unit.Life>0) return;
    Unit.FellAt=StreetClock;
    if (Unit.Person)
    {
        if (Unit.KnockVel.IsNearlyZero())
        {
            const double Angle=FMath::Fmod(Id*2.39996+StreetClock,2.*PI);
            Unit.KnockVel=FVector(140.*FMath::Cos(Angle),140.*FMath::Sin(Angle),160.);
        }
        Unit.FallFloorZ=Unit.Ground.Z;
        Unit.FallSpin=(Id%2?1.:-1.)*FMath::Clamp(Unit.KnockVel.Size2D()*.008,1.8,5.5);
        Unit.FallPitch=0.;
        Unit.FallRoll=0.;
        Unit.bKnockInit=true;
        return;
    }
    StartBurst(Unit.Ground+FVector(0,0,80));
    for (int32 N=0;N<Crowd.Num();++N)
    {
        if (Crowd[N].Life<=0) continue;
        const double Range=FVector::Dist(Crowd[N].Ground,Unit.Ground);
        if (Range<510.)
        {
            const FVector Out=(Crowd[N].Ground-Unit.Ground).GetSafeNormal2D();
            const double Push=(510.-Range)*1.1;
            HurtStreet(N,float((510.-Range)*.31),Out*Push+FVector(0,0,Push*0.55));
        }
    }
}

bool AHarborPilot::StreetRay(FVector Eye,FVector Direction,float Dt)
{
    double Best=FVector::Dist(Eye,BeamEnd);
    int32 Pick=INDEX_NONE;
    for (int32 N=0;N<Crowd.Num();++N)
    {
        const auto& Unit=Crowd[N];
        if (Unit.Life<=0 || N==Riding) continue;
        const FRotator Facing(0,Unit.Yaw,0);
        const FVector Origin=Facing.UnrotateVector(Eye-Unit.Ground-FVector(0,0,Unit.Half.Z));
        const FVector Ray=Facing.UnrotateVector(Direction);
        double NearHit=0,FarHit=Best;
        if (StreetContact::Clip(Origin.X,Ray.X,Unit.Half.X,NearHit,FarHit) &&
            StreetContact::Clip(Origin.Y,Ray.Y,Unit.Half.Y,NearHit,FarHit) &&
            StreetContact::Clip(Origin.Z,Ray.Z,Unit.Half.Z,NearHit,FarHit))
        {
            Best=NearHit;
            Pick=N;
        }
    }
    if (Pick==INDEX_NONE) return false;
    BeamEnd=Eye+Best*Direction;
    SurfaceNormal=-Direction;
    auto& Unit=Crowd[Pick];
    HurtStreet(Pick,Dt*(Unit.Person?245.f:Unit.Bike?160.f:105.f),
        Unit.Person?Direction*260.+FVector(0,0,180.):FVector::ZeroVector);
    StreetPrompt=Unit.Life<=0 ? FString(Unit.Person?TEXT("Down"):TEXT("Vehicle destroyed")) :
        FString::Printf(TEXT("%s   %.0f%%"),Unit.Person?TEXT("Health"):TEXT("Hull"),Unit.Life);
    return true;
}

bool AHarborPilot::RideInput(APlayerController* PC,float Dt)
{
    StreetPrompt.Reset();
    auto* Movement=GetCharacterMovement();
    const bool Use=PC->WasInputKeyJustPressed(EKeys::X);
    const bool Hire=PC->WasInputKeyJustPressed(EKeys::Z);
    if (Riding==INDEX_NONE)
    {
        if (!Movement->IsMovingOnGround()) return false;
        int32 Nearby=INDEX_NONE;
        double Best=535.;
        for (int32 N=0;N<Crowd.Num();++N)
        {
            const auto& Candidate=Crowd[N];
            const double Range=FVector::Dist(Candidate.Ground+FVector(0,0,90),GetActorLocation());
            if (Candidate.Life<=0 || Range>=Best || (Candidate.Person && Range>175.)) continue;
            if (Hire && (Candidate.Person || Candidate.Bike || Candidate.Parked)) continue;
            Nearby=N;
            Best=Range;
        }
        if (Nearby==INDEX_NONE) return false;
        auto& Unit=Crowd[Nearby];
        if (Unit.Person)
        {
            StreetPrompt=TEXT("X   Greet");
            if (Use) Unit.StopUntil=StreetClock+2.5f;
            if (Unit.StopUntil>StreetClock) StreetPrompt=TEXT("Local: The beach is west of the market.");
            return false;
        }
        StreetPrompt=Unit.Bike?TEXT("X   Ride motorcycle"):Unit.Parked?TEXT("X   Drive parked car"):TEXT("X   Take car     Z   Hire driver ($10)");
        if (!Use && !Hire) return false;
        if (Hire && Wallet<10) { StreetPrompt=TEXT("Insufficient fare"); return false; }
        Riding=Nearby;
        Chauffeur=Hire;
        if (Hire) Wallet-=10;
        Unit.Parked=true;
        DriveSpeed=0;
        Movement->StopMovementImmediately();
        Movement->DisableMovement();
        Spine->SetVisibility(false,true);
        bHeating=bContact=false;
        HeatTime=0;
    }
    else if (Use || Crowd[Riding].Life<=0 || bRetryRequested)
    {
        auto& Unit=Crowd[Riding];
        const FVector Side=FRotator(0,Unit.Yaw,0).Vector();
        const FVector Center=Unit.Ground+FVector(0,0,108);
        FCollisionQueryParams Filter;
        Filter.AddIgnoredActor(this);
        for (double Offset : {178.,-178.,0.})
        {
            const FVector Exit=Center+Side*Offset;
            if (GetWorld()->LineTraceTestByChannel(Center,Exit,ECC_Visibility,Filter)) continue;
            SetActorLocation(Exit);
            break;
        }
        Riding=INDEX_NONE;
        Spine->SetVisibility(true,true);
        Movement->SetMovementMode(MOVE_Falling);
        DriveSpeed=0;
        return false;
    }

    auto& Vehicle=Crowd[Riding];
    auto Held=[PC](FKey Key){return int32(PC->IsInputKeyDown(Key));};
    const double Throttle=Held(EKeys::W)-Held(EKeys::S);
    const double Steer=Held(EKeys::D)-Held(EKeys::A);
    if (Chauffeur && (Throttle || Steer || Held(EKeys::SpaceBar))) Chauffeur=false;
    const double Step=FMath::Min(double(Dt),.08);
    DriveSpeed=StreetContact::Speed(DriveSpeed,Chauffeur?.36:Throttle,Held(EKeys::SpaceBar)!=0,Step);
    const double ProposedYaw=Vehicle.Yaw+Steer*Step*97.*FMath::Clamp(DriveSpeed/370.,-1.,1.);
    const FRotator Heading(0,ProposedYaw,0);
    FVector Next=Vehicle.Ground+Heading.RotateVector(FVector(0,DriveSpeed*Step,0));
    const bool InPark=GrandPark::Inside(Next.X,Next.Y);
    if (InPark) Next.Z=-2020.+GrandPark::Height(Next.X,Next.Y);
    FCollisionQueryParams Filter;
    Filter.AddIgnoredActor(this);
    FHitResult FloorHit;
    const bool Grounded=GetWorld()->LineTraceSingleByChannel(FloorHit,Next+FVector(0,0,44),
        Next-FVector(0,0,48),ECC_Visibility,Filter);
    bool Blocked=!Grounded || GetWorld()->OverlapBlockingTestByChannel(Next+FVector(0,0,Vehicle.Half.Z+(InPark?89:18)),
        Heading.Quaternion(),ECC_Visibility,FCollisionShape::MakeBox(Vehicle.Half),Filter);
    for(int32 N=0;N<Crowd.Num() && !Blocked;++N)
    {
        auto& Other=Crowd[N];
        if (N==Riding || Other.Life<=0) continue;
        const FVector Gap=Heading.UnrotateVector(Other.Ground-Next);
        const bool Crosswise=FMath::Abs(FMath::Sin(FMath::DegreesToRadians(Other.Yaw-ProposedYaw)))>.7;
        if (FMath::Abs(Gap.X)>Vehicle.Half.X+(Crosswise?Other.Half.Y:Other.Half.X) || FMath::Abs(Gap.Y)>Vehicle.Half.Y+(Crosswise?Other.Half.X:Other.Half.Y) ||
            FMath::Abs(Gap.Z)>95. || Gap.Y*DriveSpeed<=0.) continue;
        if (Other.Person && FMath::Abs(DriveSpeed)>120.)
        {
            const FVector HitDir=Heading.RotateVector(FVector(FMath::Sign(Gap.X)*0.45,FMath::Sign(DriveSpeed),0.)).GetSafeNormal();
            const double KnockSpd=FMath::Clamp(FMath::Abs(DriveSpeed)*0.88,240.,780.);
            const FVector Launch=HitDir*KnockSpd+FVector(0,0,FMath::Clamp(KnockSpd*0.44,150.,340.));
            HurtStreet(N,FMath::Max(100.f,float(FMath::Abs(DriveSpeed)*.32)),Launch);
        }
        else
        {
            Blocked=true;
            if (FMath::Abs(DriveSpeed)>550.) HurtStreet(N,float(FMath::Abs(DriveSpeed)*.055));
        }
    }
    if (Blocked)
    {
        if (FMath::Abs(DriveSpeed)>550.) HurtStreet(Riding,float(FMath::Abs(DriveSpeed)*.032));
        DriveSpeed=0;
        Chauffeur=false;
    }
    else
    {
        Vehicle.Ground=FloorHit.ImpactPoint;
        Vehicle.Yaw=ProposedYaw;
        Vehicle.Distance+=DriveSpeed*Step;
    }
    SetActorLocation(Vehicle.Ground+FVector(0,0,115));
    PC->SetControlRotation(FRotator(-14,Vehicle.Yaw+90.,0));
    if (auto* Boom=FindComponentByClass<USpringArmComponent>())
    {
        Boom->TargetArmLength=Vehicle.Bike?485.f:710.f;
        Boom->SocketOffset=FVector(0,0,125);
    }
    StreetPrompt=FString::Printf(TEXT("%s   %d km/h    Hull %.0f%%    X Exit    Space Brake"),
        Chauffeur?TEXT("Hired ride"):TEXT("WASD Drive"),int32(FMath::Abs(DriveSpeed)*.036),Vehicle.Life);
    bToggleRequested=bJumpRequested=false;
    AnimateDistrict(Dt);
    return true;
}
