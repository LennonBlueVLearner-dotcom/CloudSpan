#include "SpanMode.h"

#include "SpanWalkway.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void ASpanMode::ObserveOverload(int32 MemberId,double Ratio)
{
    if (MemberId>=0 && Ratio>1.) ++Warnings;
}
void ASpanMode::ObserveBreak(const FSpanForecast& Failure)
{
    if (Failure.bComplete && Failure.Breaks.Num()>0) ++BreakEvents;
}

void ASpanMode::WalkTest()
{
    const int32 K=Frame;
    auto Check=[&](bool Passed,const TCHAR* Name)
    {
        if (!Passed) {bWalkError=true; UE_LOG(LogTemp,Error,TEXT("CLOUDSPAN_WALK_FAIL %s"),Name);}
        ++WalkCount;
        WalkChecks+=FString::Printf(TEXT("%d,%s,%d\n"),K,Name,int(Passed));
    };
    const FVector Bank(-800,0,0);
    if (K==3)
    {
        WalkChecks=TEXT("frame,test,pass\n");
        WalkTrace=TEXT("frame,feet_cm,character_base,grounded_loads,ratio,broken,deck_instances,overload_events,break_events\n");
        Walkway=GetWorld()->SpawnActor<ASpanWalkway>(Bank,FRotator::ZeroRotator);
        Check(Walkway && Walkway->bReady,TEXT("spawn portable actor"));
        if (!Walkway) {Finish(false);return;}
        Check(Walkway->Deck->GetInstanceCount()==4 && Walkway->Struts->GetInstanceCount()==4 &&
            Walkway->Latch->GetLinks().Num()==6,TEXT("sockets and instances"));
        const auto Good=Walkway->PreviewCargo(FVector::ZeroVector,2100.);
        Check(Good.bValid && Good.bSafe,TEXT("single load on braced span"));
        Walkway->EndLocalCm=FVector(700,950,250);
        Check(Walkway->RebuildWalkway(),TEXT("diagonal slope rebuild"));
        FTransform Pose;
        Walkway->Deck->GetInstanceTransform(3,Pose,true);
        Check(Pose.TransformPosition(FVector(50,0,50)).Equals(Bank+Walkway->EndLocalCm,.02),TEXT("last walking surface aligns"));
        Check(Walkway->SetCargo(TEXT("Cart"),Bank+Walkway->EndLocalCm*.5,320.),TEXT("world cargo accepted"));
        Walkway->SampleNow();
        Check(!Walkway->bBroken && Walkway->LastReport.PeakRatio>0.,TEXT("cargo sampled"));
        Check(!Walkway->SetCargo(TEXT("Cart"),Bank+FVector(0,5000,0),320.) &&
            !Walkway->RemoveCargo(TEXT("Cart")),TEXT("off deck cargo removed"));
        Walkway->EndLocalCm=FVector::ZeroVector;
        Check(!Walkway->RebuildWalkway() && Walkway->Deck->GetInstanceCount()==0 && !Walkway->LastError.IsEmpty(),
            TEXT("bad geometry leaves no old collision"));
        Walkway->EndLocalCm=FVector(1600,0,0);
        Walkway->bBraces=false;
        Check(Walkway->RebuildWalkway() && Walkway->LastReport.bSafe,TEXT("unbraced bridge self weight"));
        const int64 Before=Walkway->Stress->GetRevision();
        const auto Bad=Walkway->PreviewCargo(FVector::ZeroVector,3200.);
        Check(Bad.bValid && !Bad.bSafe && !Walkway->bBroken && Walkway->Stress->GetRevision()==Before,
            TEXT("unsafe preview is read only"));
        Walkway->OnOverload.AddDynamic(this,&ASpanMode::ObserveOverload);
        Walkway->OnBreak.AddDynamic(this,&ASpanMode::ObserveBreak);
        Walker=GetWorld()->SpawnActor<ACharacter>(FVector(0,0,213),FRotator::ZeroRotator);
        APlayerController* PC=GetWorld()->GetFirstPlayerController();
        Check(PC && Walker,TEXT("spawn test character"));
        if (!Walker || !PC){Finish(false);return;}
        PC->Possess(Walker);
        Walker->GetCharacterMovement()->Mass=100.f;
        Walker->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        Walkway->TrackCharacter(Walker);
    }
    if (K<3 || !Walker || !Walkway) return;
    const bool OnDeck=Walker->GetMovementBaseObject()==Walkway->Deck.Get();
    const double Height=Walker->GetActorLocation().Z-Walker->GetSimpleCollisionHalfHeight();
    WalkTrace+=FString::Printf(TEXT("%d,%.4f,%d,%d,%.8f,%d,%d,%d,%d\n"),K,Height,int(OnDeck),Walkway->GroundedCharacters,
        Walkway->LastReport.PeakRatio,int(Walkway->bBroken),Walkway->Deck->GetInstanceCount(),Warnings,BreakEvents);
    auto HasSurface=[&]()
    {
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(SpanBaseTest),false,Walker);
        return GetWorld()->LineTraceSingleByChannel(Hit,FVector(0,0,350),FVector(0,0,-120),ECC_Visibility,Params)
            && Hit.GetComponent()==Walkway->Deck.Get();
    };
    if (K==8) Check(Walkway->GroundedCharacters==0,TEXT("falling character adds no load"));
    if (K==61)
    {
        Check(OnDeck && Height>=-1. && Height<=6. && HasSurface(),TEXT("real capsule is based on deck"));
        Check(Walkway->GroundedCharacters==1,TEXT("player plus explicit tracker counted once"));
        Check(FMath::Abs(Walkway->LastReport.PeakRatio-Walkway->PreviewCargo(FVector::ZeroVector,100.).PeakRatio)<1.e-5,
            TEXT("grounded character equals point load"));
        Walker->Jump();
    }
    if (K==70) Walker->StopJumping();
    if (K==81) Check(!OnDeck && Height>5. && Walkway->GroundedCharacters==0,TEXT("jump removes load"));
    if (K==146)
    {
        Check(OnDeck && Walkway->GroundedCharacters==1,TEXT("landing restores load"));
        Walkway->bBreakOnOverload=false;
        Walkway->CharacterMassScale=32.;
    }
    if (K==154)
    {
        Check(!Walkway->LastReport.bSafe && !Walkway->bBroken && Warnings==1 && BreakEvents==0 && HasSurface(),
            TEXT("warning mode keeps collision and warns once"));
        Walkway->bBreakOnOverload=true;
    }
    if (K==164)
    {
        Check(Walkway->bBroken && Walkway->LastFailure.bComplete && BreakEvents==1 && Warnings==1,TEXT("one overload and one break event"));
        Check(!HasSurface() && Walkway->Deck->GetInstanceCount()<4,TEXT("real collision removed at failure"));
        Check(Walkway->Latch->GetLinks().Num()==Walkway->Stress->GetMembers().Num(),TEXT("registries agree after break"));
    }
    if (K==220)
    {
        Check(!OnDeck && Height<-120.,TEXT("character falls through opening"));
        Walkway->CharacterMassScale=1.;
        Walkway->bBraces=true;
        Check(Walkway->RebuildWalkway() && !Walkway->bBroken && HasSurface(),TEXT("repair restores physical deck"));
        Walker->SetActorLocation(FVector(0,0,215),false,nullptr,ETeleportType::TeleportPhysics);
        Walker->GetCharacterMovement()->StopMovementImmediately();
        Walker->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    }
    if (K==277)
    {
        Check(OnDeck && Walkway->GroundedCharacters==1 && Walkway->LastReport.bSafe,TEXT("can land after repair"));
        Walkway->TrackCharacter(Walker,false);
        Walkway->bCountPlayers=false;
    }
    if (K==282)
    {
        Check(Walkway->GroundedCharacters==0,TEXT("opt out of player sampling"));
        const auto Encoding=FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM;
        bool Written=FFileHelper::SaveStringToFile(WalkTrace,*(Out/TEXT("CollisionTrace.csv")),Encoding);
        Written&=FFileHelper::SaveStringToFile(WalkChecks,*(Out/TEXT("WalkChecks.csv")),Encoding);
        UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_WALK checks=%d warnings=%d breaks=%d"),WalkCount,Warnings,BreakEvents);
        Finish(!bWalkError && Written);
    }
}
