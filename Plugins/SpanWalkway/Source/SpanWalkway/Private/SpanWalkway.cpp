#include "SpanWalkway.h"

#include "TwinLatchComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ASpanWalkway::ASpanWalkway()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Landing")));
    Deck=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Deck"));
    Struts=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Struts"));
    Latch=CreateDefaultSubobject<UTwinLatchComponent>(TEXT("Latch"));
    Stress=CreateDefaultSubobject<USpanStressComponent>(TEXT("Stress"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Block(TEXT("/Engine/BasicShapes/Cube.Cube"));
    for (UInstancedStaticMeshComponent* Mesh : {Deck.Get(),Struts.Get()})
    {
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetCanEverAffectNavigation(false);
        if (Block.Succeeded()) Mesh->SetStaticMesh(Block.Object);
    }
    Deck->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Struts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DeckSection.MassKgPerM=60.;
    DeckSection.BendingKNm=39.;
    BraceSection.MassKgPerM=26.;
    BraceSection.AxialRigidityKN=125000.;
    BraceSection.BendingRigidityKNm2=730.;
    BraceSection.TorsionalRigidityKNm2=380.;
    BraceSection.TensionKN=190.;
    BraceSection.CompressionKN=155.;
    BraceSection.BendingKNm=23.;
    BraceSection.ShearKN=52.;
    BraceSection.TorsionKNm=16.;
}

void ASpanWalkway::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    RebuildWalkway();
}

void ASpanWalkway::BeginPlay()
{
    // Placed actors can arrive from a cooked map without rerunning OnConstruction.
    RebuildWalkway();
    Super::BeginPlay();
}

bool ASpanWalkway::RebuildWalkway()
{
    bBroken=bReady=bWarned=false;
    GroundedCharacters=BuiltBays=0;
    LastReport=FSpanReport();
    LastFailure=FSpanForecast();
    LastError.Reset();
    Cargo.Reset(); StrutIds.Reset();
    Deck->ClearInstances(); Struts->ClearInstances();
    Deck->SetMaterial(0,DeckMaterial); Struts->SetMaterial(0,BraceMaterial);
    const FVector Gravity(0,0,-9.81);
    auto Reject=[&](const FString& Why)
    {
        LastError=Why;
        Latch->Restore({},{});
        FString Ignored;
        Stress->SetFrame({},{},Gravity,Ignored);
        Deck->ClearInstances(); Struts->ClearInstances();
        return false;
    };
    if (!Deck->GetStaticMesh() || !Struts->GetStaticMesh())
        return Reject(TEXT("The example uses the engine's 100 cm unit cube."));
    if (!GetActorScale3D().Equals(FVector::OneVector,1.e-6) || EndLocalCm.ContainsNaN() ||
        Bays<2 || Bays>24 || !(WidthCm>=50. && WidthCm<=1500.) ||
        !(ThicknessCm>=5. && ThicknessCm<=150.) || !(BraceDropCm>=30. && BraceDropCm<=3000.))
        return Reject(TEXT("Check unit actor scale, bay count and dimensions."));
    const FVector Span=GetActorTransform().TransformVectorNoScale(EndLocalCm);
    StartWorld=GetActorLocation();
    Length=Span.Size();
    if (!(Length>=Bays*50. && Length<=Bays*2500.) || FMath::Abs(Span.Z)>.5*Length)
        return Reject(TEXT("Use 50-2500 cm per bay and a slope up to 30 degrees."));
    Axis=Span/Length;
    Across=(FVector::UpVector^Axis).GetSafeNormal();
    const FVector Up=Axis^Across;
    BuiltWidth=WidthCm;
    BuiltBays=Bays;

    TArray<FTLAnchor> Points;
    TArray<FSpanJoint> Joints;
    auto Joint=[&](FVector P,bool Fixed)
    {
        FSpanJoint J;
        J.Id=Joints.Num();J.Position=P;J.bFixed=Fixed;
        Joints.Add(J);
        FTLAnchor A;
        A.Id=J.Id;A.Position=P;A.Up=Up;A.Capacity=4;
        Points.Add(A);
    };
    const FVector First=StartWorld-Up*(ThicknessCm*.5);
    for (int32 I=0;I<=Bays;++I) Joint(First+Span*(double(I)/Bays),I==0 || I==Bays);
    if (bBraces)
    {
        Joint(First-FVector::UpVector*BraceDropCm,true);
        Joint(First+Span-FVector::UpVector*BraceDropCm,true);
    }
    if (!Latch->Restore(Points,{})) return Reject(TEXT("Invalid anchor registry."));

    TArray<FSpanMember> Members;
    FTLPart Shape;
    Shape.LocalA=FVector(-50,0,0);Shape.LocalB=FVector(50,0,0);
    Shape.MinScale=.01;Shape.MaxScale=100.;
    auto Install=[&](int32 A,int32 B,bool Support)
    {
        FSpanMember M;
        M.Id=Members.Num();M.A=A;M.B=B;
        M.Section=Support?BraceSection:DeckSection;
        const FTLFit Preview=Latch->Preview(A,B,Shape,{});
        const FTLFit Fit=Latch->Commit(M.Id,Preview,Shape,{});
        if (!Fit.IsValid()) return false;
        FTransform Pose=Fit.Transform;
        const double S=Pose.GetScale3D().X;
        if (!Support)
        {
            Pose.SetScale3D(FVector(S,WidthCm/100.,ThicknessCm/100.));
            Deck->AddInstance(Pose,true);
        }
        else
        {
            // Paired rails are visually separate but represent one logical member in the load model.
            const double Side=FMath::Min(22.,WidthCm*.22);
            Pose.SetScale3D(FVector(S,Side/100.,Side/100.));
            for (double Sign : {-1.,1.})
            {
                Pose.SetLocation(Fit.Transform.GetLocation()+Across*(Sign*WidthCm*.36));
                Struts->AddInstance(Pose,true);
                StrutIds.Add(M.Id);
            }
        }
        Members.Add(M);
        return true;
    };
    for (int32 I=0;I<Bays;++I) if (!Install(I,I+1,false)) return Reject(TEXT("Deck fit failed."));
    if (bBraces && (!Install(Bays+1,1,true) || !Install(Bays+2,Bays-1,true))) return Reject(TEXT("Brace fit failed."));
    FString Why;
    if (!Stress->SetFrame(Joints,Members,Gravity,Why)) return Reject(Why);
    LastReport=Stress->Evaluate({});
    if (!LastReport.bValid) return Reject(LastReport.Error);
    bReady=true;
    return true;
}

bool ASpanWalkway::MakeLoad(FVector Point,double Mass,FSpanLoad& Out) const
{
    if (!bReady || bBroken || Point.ContainsNaN() || !(Mass>0. && Mass<=1.e7)) return false;
    const FVector Delta=Point-StartWorld;
    const double Along=Delta|Axis;
    if (Along<-.01 || Along>Length+.01 || FMath::Abs(Delta|Across)>BuiltWidth*.5+.01) return false;
    const double T=FMath::Clamp(Along/Length,0.,1.)*BuiltBays;
    Out.bOnMember=true;
    Out.Id=FMath::Min(BuiltBays-1,FMath::FloorToInt(T));
    Out.Alpha=T-Out.Id;
    Out.ForceKN=FVector(0,0,-Mass*.00981);
    return true;
}

bool ASpanWalkway::SetCargo(FName CargoId,FVector WorldPoint,double MassKg)
{
    if (CargoId.IsNone()) return false;
    FSpanLoad Load;
    if (!MakeLoad(WorldPoint,MassKg,Load))
    {
        Cargo.Remove(CargoId);
        return false;
    }
    if (Cargo.Num()>=256 && !Cargo.Contains(CargoId)) return false;
    Cargo.Add(CargoId,Load);
    return true;
}

bool ASpanWalkway::RemoveCargo(FName CargoId)
{
    return Cargo.Remove(CargoId)>0;
}

FSpanReport ASpanWalkway::PreviewCargo(FVector WorldPoint,double MassKg) const
{
    FSpanLoad Load;
    if (MakeLoad(WorldPoint,MassKg,Load)) return Stress->Evaluate({Load});
    FSpanReport Invalid;
    Invalid.Error=TEXT("Require an intact walkway, an on-deck point and a positive payload.");
    return Invalid;
}

void ASpanWalkway::TrackCharacter(ACharacter* Character,bool bTrack)
{
    if (!IsValid(Character)) return;
    const TWeakObjectPtr<ACharacter> Handle(Character);
    if (bTrack) Watched.AddUnique(Handle);
    else Watched.Remove(Handle);
}
void ASpanWalkway::SampleNow()
{
    if (!bReady || bBroken || bSampling) return;
    TGuardValue<bool> Guard(bSampling,true);
    Watched.RemoveAll([](const auto& W){return !W.IsValid();});
    TArray<TWeakObjectPtr<ACharacter>> Characters=Watched;
    if (bCountPlayers && GetWorld())
    {
        for (FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)
        {
            if (APlayerController* PC=It->Get())
                if (ACharacter* Person=PC->GetCharacter()) Characters.AddUnique(TWeakObjectPtr<ACharacter>(Person));
        }
    }
    TArray<FSpanLoad> Loads;
    Cargo.GenerateValueArray(Loads);
    GroundedCharacters=0;
    for (const auto& Weak:Characters)
    {
        ACharacter* Person=Weak.Get();
        if (!Person || Person->GetMovementBaseObject()!=Deck.Get()) continue;
        UCharacterMovementComponent* Move=Person->GetCharacterMovement();
        if (!Move || !Move->IsMovingOnGround()) continue;
        const FVector Foot=Person->GetActorLocation()-FVector::UpVector*Person->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        // A capsule still touching the edge may have its centre just outside. Clamp its contact line.
        const double Approx=FMath::Clamp(((Foot-StartWorld)|Axis),0.,Length);
        FSpanLoad Load;
        if (MakeLoad(StartWorld+Axis*Approx,Move->Mass*CharacterMassScale,Load))
        {
            ++GroundedCharacters;
            Loads.Add(Load);
        }
    }
    LastReport=Stress->Evaluate(Loads);
    if (!LastReport.bValid){LastError=LastReport.Error;return;}
    LastError.Reset();
    if (LastReport.bSafe){bWarned=false;return;}
    const int64 Version=LastReport.Revision;
    if (!bWarned)
    {
        bWarned=true;
        OnOverload.Broadcast(LastReport.CriticalId,LastReport.PeakRatio);
    }
    if (!IsValid(this) || !bBreakOnOverload || !bReady || Stress->GetRevision()!=Version) return;
    if (!Stress->ApplyFailure(Version,-1,Loads,64,LastFailure))
    {
        LastError=LastFailure.Error;
        return;
    }
    bBroken=true;
    TSet<int32> Gone;
    for (const FSpanBreak& Piece:LastFailure.Breaks)
    {
        Latch->Release(Piece.Id);
        Gone.Add(Piece.Id);
    }
    // Remove in reverse index order. No further samples occur until the entire bridge is rebuilt.
    for (int32 I=BuiltBays-1;I>=0;--I) if (Gone.Contains(I)) Deck->RemoveInstance(I);
    for (int32 I=StrutIds.Num()-1;I>=0;--I) if (Gone.Contains(StrutIds[I])) Struts->RemoveInstance(I);
    Cargo.Reset();
    GroundedCharacters=0;
    const FSpanForecast Snapshot=LastFailure;
    OnBreak.Broadcast(Snapshot);
}

void ASpanWalkway::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    SampleNow();
}
