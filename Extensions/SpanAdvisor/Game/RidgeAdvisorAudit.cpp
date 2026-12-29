#include "RidgeAdvisor.h"
#include "SpanMode.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"

namespace Ridge
{
bool RunAdvisorAudit(ASpanMode& Host)
{
    using State=ESpanSearchState;
    USpanAdvisorComponent* Solver=NewObject<USpanAdvisorComponent>(&Host);
    USpanStressComponent* Baseline=NewObject<USpanStressComponent>(&Host);
    FString Notes, Rows=TEXT("stage,reference,mask,cost,budget,within,pass,peak,critical,case,choices,rank\n");
    FString Summary=TEXT("stage,reference,positions,masks,pass,affordable,frontier,min_pass_cost,mask,peak,full_units,cheap_units,full_ms,cheap_ms,max_step_ms\n");
    int32 Errors=0,Checks=0,Verified=0;
    auto Expect=[&](bool Value,const FString& Label)
    {
        ++Checks;
        Notes+=(Value?TEXT("PASS  "):TEXT("FAIL  "))+Label+TEXT("\n");
        if (!Value){++Errors;UE_LOG(LogTemp,Error,TEXT("ADVISOR_CHECK %s"),*Label);}
    };
    double Longest=0.;
    auto Run=[&](const FSpanAdvisorQuery& Q,int32 Slice=160)
    {
        const double T0=FPlatformTime::Seconds();
        const bool Started=Solver->StartSearch(Q,false);
        if (!Started) {Expect(false,Solver->GetLastError());return 0.;}
        float Previous=0.f;
        bool bMonotonic=true;
        for (int32 Pass=0;Pass<100000 && Solver->GetSearchState()==State::Searching;++Pass)
        {
            const double A=FPlatformTime::Seconds();
            const int64 Count=Solver->GetWorkDone();
            Solver->StepSearch(Slice,2.5);
            Longest=FMath::Max(Longest,1000.*(FPlatformTime::Seconds()-A));
            const float Progress=Solver->GetProgress();
            bMonotonic&=Progress>=Previous && Progress<=1.f && Solver->GetWorkDone()-Count<=Slice;
            Previous=Progress;
        }
        const double Duration=1000.*(FPlatformTime::Seconds()-T0);
        Expect(bMonotonic && Solver->GetSearchState()==State::Ready && Solver->GetProgress()==1.f,TEXT("time slices converge within work limit"));
        return Duration;
    };
    TArray<FSpanAdvice> All;
    TArray<FSpanMember> Output;
    FSpanAdvice Advice;
    const int64 Before=Host.Bridge->GetRevision();
    for (int32 Level=0;Level<Stages;++Level)
    for (int32 Ref=0;Ref<2;++Ref)
    {
        FRoute Map;
        Map.Init(Level);
        const FPlan& Layout=Ref?Map.Solution:Map.Initial;
        const int64 Revision=Level*2+Ref+1;
        const FString Prefix=FString::Printf(TEXT("stage %d %s  "),Level+1,Ref?TEXT("reference"):TEXT("initial"));
        FSpanAdvisorQuery Q=AdvisorQuery(Map,Layout,Revision);
        const int32 Count=1<<Map.N;
        Longest=0.;
        const double FullMs=Run(Q);
        const int64 FullUnits=Solver->GetWorkDone();
        const bool bFull=Solver->GetEvaluations(Revision,All) && All.Num()==Count &&
            FullUnits==int64(Count)*(Q.Cases.Num()+2) && Solver->GetCompletedCount()==Count;
        Expect(bFull,Prefix+TEXT("complete enumeration"));
        if (!bFull) continue;
        int32 Passing=0, Affordable=0, Cheapest=-1;
        bool bOrder=true, bSurvey=true;
        TSet<int32> Seen;
        TArray<int32> Expected;
        TArray<double> Peaks;
        TArray<int32> Prices;
        Peaks.SetNumZeroed(Count);
        Prices.SetNumZeroed(Count);
        TArray<int32> Valid;
        for (int32 I=0;I<Count;++I)
        {
            const FSpanAdvice& R=All[I];
            bOrder&=I==0 || R.Cost>All[I-1].Cost || (R.Cost==All[I-1].Cost && R.Mask>All[I-1].Mask);
            if (R.Mask<0 || R.Mask>=Count || Seen.Contains(R.Mask)){bSurvey=false;continue;}
            Seen.Add(R.Mask);
            const FPlan Plan=AdvisorPlan(Map,Layout,R.Mask);
            const FSurvey S=Map.Survey(Baseline,Plan);
            const int32 Cost=Map.Cost(Plan);
            bool bIds=true;
            int32 Steel=0;
            for (const FPiece& P0:Plan) if (P0.Tool==Girder){++Steel;bIds&=R.UpgradedIds.Contains(P0.Id());}
            bSurvey&=bIds && Steel==R.UpgradedIds.Num() && S.bReady && S.Pass()==R.bPass && !R.bUnsupported &&
                S.Critical==R.CriticalId && FMath::Abs(S.Peak-R.PeakRatio)<1.e-9 && Cost==R.Cost &&
                R.bWithinBudget==(Cost<=Map.Budget) && R.SourceRevision==Revision &&
                (R.WorstCaseIndex<0?S.PeakStep==0:Map.XAt(S.PeakStep)==-Map.Half()-Axle+Station*R.WorstCaseIndex);
            Peaks[R.Mask]=S.Peak;
            Prices[R.Mask]=Cost;
            ++Verified;
            if (!S.Pass()) continue;
            ++Passing;
            if (Cheapest<0 || Cost<Cheapest) Cheapest=Cost;
            if (Cost<=Map.Budget){++Affordable;Valid.Add(R.Mask);}
        }
        Expect(bSurvey && bOrder && Seen.Num()==Count,Prefix+TEXT("every mask agrees with game cost, pass, peak, member and worst station"));
        // Pairwise dominance reference, independent of the online price-ordered update.
        for (int32 I : Valid)
        {
            bool Dominated=false;
            for (int32 J : Valid)
            {
                if (I==J || Prices[J]>Prices[I] || Peaks[J]>Peaks[I]) continue;
                if (Prices[J]<Prices[I] || Peaks[J]<Peaks[I] || J<I){Dominated=true;break;}
            }
            if (!Dominated) Expected.Add(I);
        }
        Expected.Sort([&](int32 I,int32 J){return Prices[I]<Prices[J];});
        bool bSame=Expected.Num()==Solver->GetChoiceCount();
        for (int32 I=0;I<Expected.Num();++I)
        {
            const int32 Mask=Expected[I];
            bSame&=Solver->GetRecommendation(Revision,I,Advice,Output) && Advice.Mask==Mask &&
                Output.Num()==Q.BaseMembers.Num() && Advice.bPass && Advice.bWithinBudget;
            const FPlan Plan=AdvisorPlan(Map,Layout,Mask);
            for (int32 J=0;J<Plan.Num();++J)
                bSame&=Output.IsValidIndex(J) && Output[J].Id==Plan[J].Id() &&
                    Output[J].Section.BendingKNm==Map.Member(Plan[J]).Section.BendingKNm;
        }
        Expect(bSame,Prefix+TEXT("Pareto choices and reconstructed materials match pairwise dominance"));
        Expect(!Solver->GetRecommendation(Revision+1,0,Advice,Output) && !Output.Num() && Advice.SourceRevision==-1 &&
            !Solver->GetRecommendation(Revision,Expected.Num(),Advice,Output),Prefix+TEXT("reject stale and invalid choices"));
        for (const FSpanAdvice& R:All)
        {
            Rows+=FString::Printf(TEXT("%d,%d,%d,%d,%d,%d,%d,%.15g,%d,%d,%d,%d\n"),Level+1,Ref,R.Mask,R.Cost,Map.Budget,
                int32(R.bWithinBudget),int32(R.bPass),R.PeakRatio,R.CriticalId,R.WorstCaseIndex,Expected.Num(),Expected.IndexOfByKey(R.Mask));
        }

        bool bPins=true;
        int32 Tests=1;
        for (int32 I=0;I<Map.N;++I) Tests*=3;
        for (int32 T=0;T<Tests;++T)
        {
            int32 V0=T, Require=0, Forbid=0;
            TArray<int32> Wood,Steel;
            for (int32 K=0;K<Map.N;++K,V0/=3)
            {
                if (V0%3==1){Wood.Add(Key(K,K+1));Forbid|=1<<K;}
                if (V0%3==2){Steel.Add(Key(K,K+1));Require|=1<<K;}
            }
            int32 Matching=0, Passes=0, Good=0;
            const FSpanAdvice* Best=nullptr;
            TMap<int32,const FSpanAdvice*> ByPrice;
            for (const FSpanAdvice& R:All)
            {
                if ((R.Mask&Require)!=Require || (R.Mask&Forbid)!=0) continue;
                ++Matching;
                if (R.bPass)
                {
                    ++Passes;
                    if (R.bWithinBudget)
                    {
                        ++Good;
                        const FSpanAdvice** Prior=ByPrice.Find(R.Cost);
                        if (!Prior || (*Prior)->PeakRatio>R.PeakRatio) ByPrice.Add(R.Cost,&R);
                    }
                }
                if (!Best || (R.bPass && !Best->bPass) || (Best->bPass && R.bPass &&
                    (R.Cost<Best->Cost || (R.Cost==Best->Cost && R.PeakRatio<Best->PeakRatio))) ||
                    (!Best->bPass && !R.bPass && R.PeakRatio<Best->PeakRatio)) Best=&R;
            }
            FSpanAdviceSet Set;
            bPins&=Solver->FilterChoices(Revision,Wood,Steel,Set) && Set.MatchingCount==Matching &&
                Set.PassCount==Passes && Set.AffordablePassCount==Good && Best && Set.Preview.Mask==Best->Mask;
            TArray<int32> Keys;
            ByPrice.GetKeys(Keys); Keys.Sort();
            int32 Index=0;
            double BestRatio=2.;
            for (int32 Price:Keys)
            {
                const auto& R=*ByPrice[Price];
                if (R.PeakRatio>=BestRatio) continue;
                bPins&=Set.Choices.IsValidIndex(Index) && R.Mask==Set.Choices[Index].Mask;
                BestRatio=R.PeakRatio;
                ++Index;
            }
            bPins&=Index==Set.Choices.Num();
        }
        FSpanAdviceSet Set;
        Expect(bPins && Solver->GetWorkDone()==FullUnits,Prefix+FString::Printf(TEXT("%d material lock sets without new solves"),Tests));
        Expect(!Solver->FilterChoices(Revision,{1},{1},Set) && !Solver->FilterChoices(Revision,{1,1},{},Set) &&
            !Solver->FilterChoices(Revision,{999},{},Set) && !Solver->FilterChoices(Revision+1,{},{},Set) &&
            Set.MatchingCount==0,Prefix+TEXT("reject inconsistent, duplicate, foreign and stale locks"));

        Expect(!Solver->GetEvaluations(Revision+1,All) && !All.Num(),Prefix+TEXT("reject stale diagnostics"));
        Q.bExploreAll=false;
        for (int32 I=0;I<Q.Options.Num()/2;++I) Q.Options.Swap(I,Q.Options.Num()-1-I);
        const double CheapMs=Run(Q,31);
        const int64 CheapUnits=Solver->GetWorkDone();
        const bool bHas=Solver->GetRecommendation(Revision,0,Advice,Output);
        const int32 Winner=Expected.Num()?Expected[0]:-1;
        Expect(CheapUnits<=FullUnits && bHas==(Winner>=0) && (!bHas || (Advice.Mask==Winner && Advice.PeakRatio==Peaks[Winner])) &&
            !Solver->GetEvaluations(Revision,All),Prefix+TEXT("cheapest search matches exhaustive result with reversed input"));
        Summary+=FString::Printf(TEXT("%d,%d,%d,%d,%d,%d,%d,%d,%d,%.12g,%lld,%lld,%.4f,%.4f,%.4f\n"),
            Level+1,Ref,Q.Cases.Num()+1,Count,Passing,Affordable,Expected.Num(),Cheapest,Winner,
            Winner>=0?Peaks[Winner]:-1.,FullUnits,CheapUnits,FullMs,CheapMs,Longest);
        if (Cheapest>0)
        {
            Q.Budget=Cheapest-1;
            Run(Q,13);
            Expect(!Solver->GetChoiceCount(),Prefix+TEXT("one point short is infeasible"));
            Q.Budget=Cheapest;
            Run(Q);
            Expect(Solver->GetRecommendation(Revision,0,Advice,Output) && Advice.Cost==Cheapest,Prefix+TEXT("exact budget accepted"));
        }
    }


    Expect(Verified==928,TEXT("four routes, initial and reference support layouts, 928 masks"));
    FRoute Map;
    Map.Init(0);
    const FSpanAdvisorQuery Seed=AdvisorQuery(Map,Map.Solution,41);
    FSpanAdvisorQuery Q=Seed;
    Expect(Solver->StartSearch(Q,false) && Solver->GetProgress()==0.f,TEXT("fresh start"));
    Solver->StepSearch(0,1.);
    Solver->StepSearch(8,0.);
    Expect(Solver->GetWorkDone()==0,TEXT("invalid slice does no work"));
    Solver->StepSearch(1,50.);
    Expect(Solver->GetWorkDone()==1 && Solver->GetProgress()>0.f && !Solver->GetRecommendation(41,0,Advice,Output),
        TEXT("one unit, no partial recommendation"));
    Solver->CancelSearch();
    Expect(Solver->StepSearch()==State::Cancelled && !Solver->GetEvaluations(41,All),TEXT("cancel invalidates data"));
    auto Reject=[&](const TCHAR* Message)
    {
        Expect(!Solver->StartSearch(Q,false) && Solver->GetSearchState()==State::Failed && !Solver->GetLastError().IsEmpty() &&
            !Solver->GetChoiceCount(),Message);
        Q=Seed;
    };
    Q.Options.Add(FSpanUpgrade{});
    Reject(TEXT("missing upgrade target"));
    Q.Options[0].MemberId=Q.Options[1].MemberId;
    Reject(TEXT("duplicate upgrade"));
    Q.Options.SetNum(13);
    Reject(TEXT("limit search space"));
    Q.Options[0].Replacement.BendingKNm=-1.;
    Reject(TEXT("bad replacement capacity"));
    Q.Options[0].ExtraCost=-1;
    Reject(TEXT("negative price"));
    Q.BaseCost=MAX_int32;
    Reject(TEXT("price overflow"));
    Q.Budget=0; Q.Cases.Last().Loads.Emplace_GetRef().Id=500;
    Reject(TEXT("invalid final load even in pruned price range"));
    Q.TargetRatio=1.2;
    Reject(TEXT("bad target"));
    Q.BaseMembers[0].A=999;
    Reject(TEXT("bad connectivity"));
    Q.SourceRevision=-1;
    Reject(TEXT("bad revision"));
    Q.TargetRatio=.01;
    Run(Q);
    Expect(Solver->GetChoiceCount()==0,TEXT("stricter custom threshold enforced"));
    Q=Seed;
    Q.Options.Reset(); Q.Cases.Reset();
    Run(Q,1);
    Expect(Solver->GetChoiceCount()==1 && Solver->GetWorkDone()==2 && Solver->GetRecommendation(41,0,Advice,Output)
        && Advice.WorstCaseIndex==-1 && Advice.Mask==0,TEXT("no upgrades, rest only"));
    Q=Seed;
    for (FSpanJoint& J:Q.Joints) J.bFixed=false;
    Run(Q,23);
    Expect(!Solver->GetChoiceCount() && Solver->GetEvaluations(41,All) && All.Num()==16 && All[0].bUnsupported,
        TEXT("unsupported members cannot win"));
    Q=Seed;
    Q.Cases.Reset();
    FSpanLoad L; L.Id=Row+2;
    Q.Cases.Emplace_GetRef().Loads.Add(L);
    Run(Q,3);
    Expect(!Solver->GetChoiceCount() && Solver->GetEvaluations(41,All) && All[0].bUnsupported,TEXT("unsupported loaded joint cannot win"));
    Q=Seed;
    Q.Options[0].ExtraCost=0;
    Q.Options[0].Replacement=Q.BaseMembers[0].Section;
    Q.Cases.Reset();
    Q.bExploreAll=false;
    Run(Q,1);
    Expect(Solver->GetRecommendation(41,0,Advice,Output) && Advice.Mask==0 && Solver->GetCompletedCount()==2,
        TEXT("exact price and stress ties break by mask"));
    Q=Seed;
    Solver->StartSearch(Q,false);
    Q.BaseMembers.Reset(); Q.Options.Reset(); Q.Budget=0;
    for (int32 I=0;I<10000 && Solver->GetSearchState()==State::Searching;++I) Solver->StepSearch(1,4.);
    Expect(Solver->GetRecommendation(41,0,Advice,Output) && Advice.Cost==Seed.BaseCost &&
        Output.Num()==Seed.BaseMembers.Num(),TEXT("defensive snapshot and one-unit schedule"));
    Solver->CancelSearch();
    Expect(!Solver->GetRecommendation(41,0,Advice,Output) && !Solver->GetChoiceCount() && !Output.Num(),TEXT("cancel after ready"));
    Expect(Before==Host.Bridge->GetRevision(),TEXT("host's live bridge revision unchanged"));
    Notes+=FString::Printf(TEXT("checks=%d failures=%d masks=%d\n"),Checks,Errors,Verified);
    UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_ADVISOR checks=%d failures=%d masks=%d"),Checks,Errors,Verified);
    return FFileHelper::SaveStringToFile(Rows,*(Host.Out/TEXT("Advice.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) &&
        FFileHelper::SaveStringToFile(Summary,*(Host.Out/TEXT("Search.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) &&
        FFileHelper::SaveStringToFile(Notes,*(Host.Out/TEXT("Audit.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) &&
        !Errors;
}
}
