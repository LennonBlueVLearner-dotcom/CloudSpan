#include "SpanAdvisorComponent.h"
#include "HAL/PlatformTime.h"

USpanAdvisorComponent::USpanAdvisorComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
}

void USpanAdvisorComponent::CancelSearch()
{
    SetComponentTickEnabled(false);
    Status=ESpanSearchState::Cancelled;
    Job={};
    Active={};
    OrderedMasks.Reset(); Costs.Reset(); Indices.Reset();
    Results.Reset(); Choices.Reset();
    Done=0; NextCase=-2; WorkDone=0; LastError.Reset();
}

bool USpanAdvisorComponent::Fail(const FString& Why)
{
    Status=ESpanSearchState::Failed;
    LastError=Why;
    Results.Reset(); Choices.Reset();
    SetComponentTickEnabled(false);
    return false;
}

void USpanAdvisorComponent::Assemble(int32 Mask,TArray<FSpanMember>& Members) const
{
    Members=Job.BaseMembers;
    for (int32 I=0;I<Indices.Num();++I)
        if (Mask & (1<<I)) Members[Indices[I]].Section=Job.Options[I].Replacement;
}

bool USpanAdvisorComponent::StartSearch(const FSpanAdvisorQuery& Query,bool bAutoAdvance)
{
    CancelSearch();
    if (Query.Options.Num()>12 || Query.Joints.Num()>64 || Query.BaseMembers.Num()>160 ||
        !Query.BaseMembers.Num() || Query.Cases.Num()>4096)
        return Fail(TEXT("Expected 1..160 members, <=64 joints, <=12 options and <=4096 cases."));
    if (Query.BaseCost<0 || Query.Budget<0 || !(Query.TargetRatio>0. && Query.TargetRatio<=1.) || Query.SourceRevision<0)
        return Fail(TEXT("Costs and revision must be nonnegative. Target must be in (0,1]."));

    TMap<int32,int32> ById;
    TSet<int32> JointIds;
    for (int32 I=0;I<Query.BaseMembers.Num();++I) ById.Add(Query.BaseMembers[I].Id,I);
    for (const auto& J : Query.Joints) JointIds.Add(J.Id);
    // Validate the full domain before pruning (even if the base price exceeds budget).
    int32 LoadCount=0;
    for (const auto& Sample : Query.Cases)
    {
        if (Sample.Loads.Num()>4096 || (LoadCount+=Sample.Loads.Num())>65536) return Fail(TEXT("Too many loads."));
        for (const FSpanLoad& L : Sample.Loads)
        {
            if (L.ForceKN.ContainsNaN() || L.ForceKN.Size()>1.e8 ||
                (L.bOnMember ? !ById.Contains(L.Id) || !(L.Alpha>=0. && L.Alpha<=1.) : !JointIds.Contains(L.Id)))
                return Fail(TEXT("Invalid force, position or load target."));
        }
    }
    Job=Query;
    Job.Options.Sort([](const FSpanUpgrade& A,const FSpanUpgrade& B){return A.MemberId<B.MemberId;});
    int64 MaxCost=Query.BaseCost;
    for (int32 I=0;I<Job.Options.Num();++I)
    {
        const FSpanUpgrade& O=Job.Options[I];
        const int32* Index=ById.Find(O.MemberId);
        if (!Index || (I>0 && Job.Options[I-1].MemberId==O.MemberId))
            return Fail(TEXT("An option is duplicated or has no matching member."));
        MaxCost+=O.ExtraCost;
        if (O.ExtraCost<0 || MaxCost>MAX_int32) return Fail(TEXT("Invalid or overflowing option costs."));
        Indices.Add(*Index);
    }
    if (!Scratch) Scratch=NewObject<USpanStressComponent>(this);
    FString Why;
    const int32 Count=1<<Indices.Num();
    TArray<FSpanMember> Members;
    Assemble(Count-1,Members);
    if (!Scratch->SetFrame(Job.Joints,Members,Job.GravityMps2,Why) ||
        !Scratch->SetFrame(Job.Joints,Job.BaseMembers,Job.GravityMps2,Why))
        return Fail(Why);

    OrderedMasks.Reserve(Count); Costs.Reserve(Count);
    for (int32 Mask=0;Mask<Count;++Mask)
    {
        int32 Cost=Job.BaseCost;
        for (int32 I=0;I<Indices.Num();++I) if (Mask & (1<<I)) Cost+=Job.Options[I].ExtraCost;
        Costs.Add(Cost); OrderedMasks.Add(Mask);
    }
    OrderedMasks.Sort([this](int32 A,int32 B){return Costs[A]!=Costs[B]?Costs[A]<Costs[B]:A<B;});
    Status=ESpanSearchState::Searching;
    SetComponentTickEnabled(bAutoAdvance);
    return true;
}

void USpanAdvisorComponent::Record()
{
    // Masks arrive sorted by (price, mask). For equal prices replace only on a
    // strictly better peak. This also breaks exact peak ties by ascending mask.
    if (Active.bPass && Active.bWithinBudget && (!Choices.Num() || Active.PeakRatio<Choices.Last().PeakRatio))
    {
        if (Choices.Num() && Active.Cost==Choices.Last().Cost) Choices.Last()=Active;
        else Choices.Add(Active);
    }
    if (Job.bExploreAll) Results.Add(MoveTemp(Active));
    ++Done;
    NextCase=-2;
    if (Done==OrderedMasks.Num()) Status=ESpanSearchState::Ready;
}

void USpanAdvisorComponent::DoUnit()
{
    if (NextCase==-2)
    {
        const int32 Mask=OrderedMasks[Done];
        // A more expensive upgrade can increase the peak. Prune by price only.
        if (!Job.bExploreAll && (Costs[Mask]>Job.Budget || (Choices.Num() && Costs[Mask]>Choices[0].Cost)))
        {
            Status=ESpanSearchState::Ready;
            return;
        }
        Active={};
        Active.Mask=Mask;
        Active.Cost=Costs[Mask];
        Active.SourceRevision=Job.SourceRevision;
        Active.bWithinBudget=Active.Cost<=Job.Budget;
        Active.bPass=true;
        for (int32 I=0;I<Indices.Num();++I)
            if (Mask & (1<<I)) Active.UpgradedIds.Add(Job.Options[I].MemberId);
        TArray<FSpanMember> Members;
        Assemble(Mask,Members);
        FString Why;
        ++WorkDone;
        if (!Scratch->SetFrame(Job.Joints,Members,Job.GravityMps2,Why)){Fail(Why);return;}
        NextCase=-1;
        return;
    }

    const FSpanReport R=NextCase<0?Scratch->Evaluate({}):Scratch->Evaluate(Job.Cases[NextCase].Loads);
    ++WorkDone;
    if (!R.bValid || !FMath::IsFinite(R.PeakRatio))
    {
        Fail(R.Error.IsEmpty()?TEXT("Invalid load case result."):R.Error);
        return;
    }
    if (NextCase<0 || R.PeakRatio>Active.PeakRatio)
    {
        Active.CriticalId=R.CriticalId;
        Active.PeakRatio=R.PeakRatio;
        Active.WorstCaseIndex=NextCase;
    }
    Active.bUnsupported|=!R.DetachedIds.IsEmpty() || !R.UnsupportedJointLoads.IsEmpty();
    Active.bPass&=R.bSafe && (Job.TargetRatio==1. || R.PeakRatio<=Job.TargetRatio);
    ++NextCase;
    if (NextCase==Job.Cases.Num() || (!Job.bExploreAll && !Active.bPass)) Record();
}


ESpanSearchState USpanAdvisorComponent::StepSearch(int32 MaxWork,double Milliseconds)
{
    if (bStepping || Status!=ESpanSearchState::Searching || MaxWork<1 || !(Milliseconds>0.) ||
        !FMath::IsFinite(Milliseconds)) return Status;
    TGuardValue<bool> Guard(bStepping,true);
    const double Stop=FPlatformTime::Seconds()+.001*FMath::Min(Milliseconds,50.);
    for (int32 I=0;I<FMath::Min(MaxWork,4096);++I)
    {
        DoUnit();
        if (Status!=ESpanSearchState::Searching || FPlatformTime::Seconds()>=Stop) break;
    }
    if (Status!=ESpanSearchState::Searching)
    {
        SetComponentTickEnabled(false);
        const ESpanSearchState Finished=Status;
        OnSearchFinished.Broadcast(Finished);
        return Finished;
    }
    return Status;
}

float USpanAdvisorComponent::GetProgress() const
{
    if (Status==ESpanSearchState::Ready) return 1.f;
    if (Status!=ESpanSearchState::Searching || OrderedMasks.IsEmpty()) return 0.f;
    const double Fraction=double(NextCase+2)/double(Job.Cases.Num()+2);
    return static_cast<float>((Done+Fraction)/OrderedMasks.Num());
}

int32 USpanAdvisorComponent::GetChoiceCount() const
{
    return Status==ESpanSearchState::Ready?Choices.Num():0;
}

bool USpanAdvisorComponent::GetRecommendation(int64 CurrentRevision,int32 ChoiceIndex,FSpanAdvice& Advice,TArray<FSpanMember>& Members) const
{
    Advice={}; Members.Reset();
    if (Status!=ESpanSearchState::Ready || CurrentRevision!=Job.SourceRevision || !Choices.IsValidIndex(ChoiceIndex)) return false;
    Advice=Choices[ChoiceIndex];
    Assemble(Advice.Mask,Members);
    return true;
}

bool USpanAdvisorComponent::GetEvaluations(int64 CurrentRevision,TArray<FSpanAdvice>& Evaluations) const
{
    Evaluations.Reset();
    if (Status!=ESpanSearchState::Ready || CurrentRevision!=Job.SourceRevision || !Job.bExploreAll) return false;
    Evaluations=Results;
    return true;
}

void USpanAdvisorComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime,TickType,ThisTickFunction);
    StepSearch(FMath::Clamp(WorkPerTick,1,4096),FMath::IsFinite(TimePerTickMs)?FMath::Clamp(TimePerTickMs,.05,10.):1.5);
}
void USpanAdvisorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CancelSearch();
    Super::EndPlay(EndPlayReason);
}


bool USpanAdvisorComponent::FilterChoices(int64 CurrentRevision,const TArray<int32>& KeepBase,
    const TArray<int32>& UseReplacement,FSpanAdviceSet& Selection) const
{
    Selection={};
    if (Status!=ESpanSearchState::Ready || CurrentRevision!=Job.SourceRevision || !Job.bExploreAll ||
        KeepBase.Num()>Indices.Num() || UseReplacement.Num()>Indices.Num()) return false;
    int32 Fixed=0, Value=0;
    for (int32 Pass=0;Pass<2;++Pass)
    {
        for (int32 Id : Pass==0?KeepBase:UseReplacement)
        {
            const int32 I=Job.Options.IndexOfByPredicate([Id](const FSpanUpgrade& Opt){return Opt.MemberId==Id;});
            if (I<0 || (Fixed & (1<<I))) return false;
            Fixed|=1<<I;
            if (Pass!=0) Value|=1<<I;
        }
    }
    // A filtered frontier cannot be obtained by filtering the original frontier:
    // locking one member may remove the design that dominated another one.
    for (const FSpanAdvice& R : Results)
    {
        if ((R.Mask & Fixed)!=Value) continue;
        FSpanAdvice& P=Selection.Preview;
        if (!Selection.MatchingCount || (R.bPass && (!P.bPass || (R.Cost==P.Cost && R.PeakRatio<P.PeakRatio))) ||
            (!R.bPass && !P.bPass && R.PeakRatio<P.PeakRatio)) P=R;
        ++Selection.MatchingCount;
        if (!R.bPass) continue;
        ++Selection.PassCount;
        if (!R.bWithinBudget) continue;
        ++Selection.AffordablePassCount;
        auto& Front=Selection.Choices;
        if (Front.Num() && R.PeakRatio>=Front.Last().PeakRatio) continue;
        if (Front.Num() && R.Cost==Front.Last().Cost) Front.Last()=R;
        else Front.Add(R);
    }
    return Selection.MatchingCount>0;
}
