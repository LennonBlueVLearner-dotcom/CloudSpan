#include "RidgeSession.h"
#include "GameFramework/PlayerController.h"

namespace Ridge
{
void FSession::OpenAdvice(bool UseReference)
{
    if (Phase!=EFlow::Build || bQuit || bHelp || bHide || Trial.bOn) return;
    if (!Desk.bOpen)
    {
        Clear();
        Desk.Snapshot=Pieces;
        Desk.Level=Map.Level;
        Desk.Bridge=H.Bridge->GetRevision();
        Desk.Latch=H.Latch->GetRevision();
        Desk.Timber=Desk.Steel=0;
        Desk.bOpen=true;
        OnButton=EButton::None;
    }
    Desk.bReference=UseReference;
    Desk.bSorted=false;
    Desk.Set={};
    Desk.Index=0;
    const FPlan& Layout=UseReference?Map.Solution:Desk.Snapshot;
    const FSpanAdvisorQuery Job=AdvisorQuery(Map,Layout,++Desk.Token);
    Desk.bError=!H.Advisor->StartSearch(Job,false);
    Cue(0,.43f,1.1f);
}

void FSession::CloseAdvice()
{
    H.Advisor->CancelSearch();
    Desk.bOpen=false;
    Desk.Snapshot.Reset();
    Desk.Set={};
    Buttons.Reset();
    OnButton=EButton::None;
    Clear();
}

void FSession::LoadComparison()
{
    if (!Desk.bOpen || !Desk.bReference || Map.Level!=3) return;
    // Bays 1, 2, 6, 7 and 8 use steel. Locking a sixth steel bay at #5 shifts
    // the maximum bending demand onto #4. The numbers are computed, never stored.
    Desk.Steel=227;
    Desk.Timber=255^Desk.Steel;
    if (Desk.bSorted) FilterAdvice();
}

void FSession::FilterAdvice()
{
    TArray<int32> Wood,Steel;
    for (int32 I=0;I<Map.N;++I)
    {
        if (Desk.Timber&(1<<I)) Wood.Add(Key(I,I+1));
        if (Desk.Steel&(1<<I)) Steel.Add(Key(I,I+1));
    }
    Desk.bSorted=H.Advisor->FilterChoices(Desk.Token,Wood,Steel,Desk.Set);
    if (Desk.bSorted && Desk.bReference && Map.Level==3 &&
        (Desk.Steel==227 || Desk.Steel==243) && (Desk.Timber|Desk.Steel)==255)
    {
        // Pin all eight bays for each version of #5 and inspect both alternatives in the same immutable search.
        auto Other=[&](int32 Mask,FSpanAdvice& Preview)
        {
            TArray<int32> W,S;
            for (int32 I=0;I<Map.N;++I) ((Mask&(1<<I))?S:W).Add(Key(I,I+1));
            FSpanAdviceSet Result;
            if (!H.Advisor->FilterChoices(Desk.Token,W,S,Result)) return false;
            Preview=Result.Preview;
            return true;
        };
        Desk.bSorted=Other(227,Desk.WoodCase) && Other(243,Desk.SteelCase);
    }
    Desk.bError=!Desk.bSorted;
    Desk.Index=0;
}

void FSession::ApplyAdvice()
{
    if (!Desk.CanUse()) return;
    const FSpanAdvice Offer=Desk.Selected();
    const auto& Layout=Desk.bReference?Map.Solution:Desk.Snapshot;
    FPlan Plan=AdvisorPlan(Map,Layout,Offer.Mask);
    // A preview never mutates the active sockets or the save. Check both revisions,
    // reconstruct the proposal, then validate it again with the normal game path.
    auto* Probe=NewObject<UTwinLatchComponent>(&H);
    if (Map.Level!=Desk.Level || Pieces!=Desk.Snapshot || H.Bridge->GetRevision()!=Desk.Bridge ||
        H.Latch->GetRevision()!=Desk.Latch || Offer.SourceRevision!=Desk.Token ||
        !Offer.bPass || !Offer.bWithinBudget || Map.Cost(Plan)!=Offer.Cost || Offer.Cost>Map.Budget ||
        !Probe->Restore(Map.Sockets,Map.Links(Plan)) || !Map.Survey(H.Preview,Plan).Pass())
    {
        CloseAdvice();
        Notify(TEXT("桥梁或预算已变化，请重新试铺"));
        return;
    }
    const bool bSame=Plan.Num()==Pieces.Num() && !Plan.ContainsByPredicate([&](const FPiece& P0){return !Pieces.Contains(P0);});
    CloseAdvice();
    if (bSame) {Notify(TEXT("当前桥面已采用这套方案"));return;}
    bGuide=false;
    Edit(Plan);
    Cue(1,.53f);
    Notify(FString::Printf(TEXT("试铺完成   ·   用了 %d 点   ·   空格试车，Z 撤销"),Offer.Cost),2.7);
}

void FSession::AdviceInput(P AtPos,double Dt)
{
    Cursor=AtPos;
    OnButton=Button(Cursor/Scale);
    auto Press=[&](FKey K){return PC->WasInputKeyJustPressed(K);};
    const EButton Hit=Press(EKeys::LeftMouseButton)?OnButton:EButton::None;
    if (Press(EKeys::Escape) || Press(EKeys::B) || Hit==EButton::AdviceCancel)
    {
        CloseAdvice();return;
    }
    if (Press(EKeys::Tab) || (Hit==EButton::AdviceOwn && Desk.bReference) || (Hit==EButton::AdviceReference && !Desk.bReference))
    {
        OpenAdvice(!Desk.bReference);return;
    }
    if (Desk.bError) return;
    if (!Desk.bSorted)
    {
        const ESpanSearchState Next=H.Advisor->StepSearch(2048,FMath::Clamp(Dt*280.,2.5,6.5));
        if (Next==ESpanSearchState::Ready) FilterAdvice();
        else if (Next!=ESpanSearchState::Searching) Desk.bError=true;
        // A key pressed during computation cannot silently apply the just-finished result.
        return;
    }
    if (Press(EKeys::V) || Hit==EButton::DemoWood){LoadComparison();return;}
    if (Hit==EButton::DemoSteel && Desk.bReference && Map.Level==3)
    {
        Desk.Steel=243;Desk.Timber=255^Desk.Steel;FilterAdvice();return;
    }
    if ((Press(EKeys::P) || Hit==EButton::AdviceFreeze) && Desk.CanUse())
    {
        Desk.Steel=Desk.Selected().Mask;
        Desk.Timber=((1<<Map.N)-1)^Desk.Steel;
        FilterAdvice();return;
    }
    if (Press(EKeys::A) || Hit==EButton::AdviceClear)
    {
        Desk.Timber=Desk.Steel=0;FilterAdvice();return;
    }
    const int32 I=int32(Hit)-int32(EButton::Bay0);
    if (I>=0 && I<Map.N)
    {
        const int32 Bit=1<<I;
        if (Desk.Timber&Bit){Desk.Timber^=Bit;Desk.Steel|=Bit;}
        else if (Desk.Steel&Bit) Desk.Steel^=Bit;
        else Desk.Timber|=Bit;
        FilterAdvice();Cue(0,.32f,1.19f);return;
    }
    const int32 Count=Desk.Set.Choices.Num();
    if (!Count) return;
    const int32 Offer=int32(Hit)-int32(EButton::Offer0);
    if (Offer>=0 && Offer<4 && Desk.Set.Choices.IsValidIndex(Desk.PageStart()+Offer)) Desk.Index=Desk.PageStart()+Offer;
    if (Press(EKeys::Left) || Hit==EButton::AdvicePrev) Desk.Index=(Desk.Index+Count-1)%Count;
    if (Press(EKeys::Right) || Hit==EButton::AdviceNext) Desk.Index=(Desk.Index+1)%Count;
    if (Press(EKeys::Enter) || Hit==EButton::AdviceApply) ApplyAdvice();
}
}
