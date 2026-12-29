#include "RidgeSession.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"

namespace Ridge
{
bool FSession::AdvisorTest(double Dt)
{
    const int32 F=++Desk.Frame;
    auto Next=[&](){++Desk.Exam;Desk.Frame=0;ReplayCursor=P(-900,-900);};
    auto Type=[&](int32 Frame,FKey K)
    {
        if (F==Frame || F==Frame+1)
        {
            FInputKeyEventArgs Args;
            Args.Key=K;
            Args.Event=F==Frame?IE_Pressed:IE_Released;
            Args.AmountDepressed=F==Frame?1.f:0.f;
            Args.InputDevice=FInputDeviceId::CreateFromInternalId(0);
            Args.Viewport=PC->GetWorld()->GetGameViewport()->Viewport;
            PC->InputKey(Args);
        }
    };
    auto ClickAt=[&](int32 Frame,EButton Id)
    {
        if (F==Frame-1)
        {
            const FClickRect* Rect=Buttons.FindByPredicate([&](const FClickRect& B){return B.Action==Id;});
            Check(Rect!=nullptr,TEXT("advisor hit target registered"));
            if (Rect) ReplayCursor=(Rect->Min+Rect->Max)*(.5*Scale);
        }
        Type(Frame,EKeys::LeftMouseButton);
        if (F==Frame+2) ReplayCursor=P(-900,-900);
    };
    if (F>1500 || Desk.bError)
    {
        Check(false,FString::Printf(TEXT("advisor timed out or failed at %d"),Desk.Exam));return true;
    }
    switch (Desk.Exam)
    {
    case 0:
        if (F==2)
        {
            Select(0);
            auto Query=AdvisorQuery(Map,Map.Solution,9);
            Query.bExploreAll=false;
            Check(H.Advisor->StartSearch(Query),TEXT("start auto-tick component"));
        }
        if (F>=20 && H.Advisor->GetSearchState()==ESpanSearchState::Ready)
        {
            Check(H.Advisor->GetChoiceCount()==1 && !H.Advisor->IsComponentTickEnabled(),TEXT("auto tick completes then stops"));
            Next();
        }
        break;
    case 1:
        if (F==5) Capture(TEXT("01-Builder"));
        Type(8,EKeys::B);Input(Dt);
        if (F>10 && Desk.bSorted)
        {
            Check(Desk.bOpen && !Desk.bReference && !Desk.CanUse() && Desk.Selected().bPass &&
                Desk.Selected().Cost==30 && Pieces==Map.Initial,TEXT("B opens with own supports and five-point shortfall"));
            Capture(TEXT("02-Shortfall"));Next();
        }
        break;
    case 2:
        Type(6,EKeys::Enter);Type(12,EKeys::Tab);Input(Dt);
        if (F==10) Check(Desk.bOpen && Undo.Num()==0,TEXT("ineligible enter ignored"));
        if (F>15 && Desk.bSorted)
        {
            Check(Desk.CanUse() && Desk.bReference && Desk.Selected().Cost==22,TEXT("Tab previews reference supports"));
            Next();
        }
        break;
    case 3:
        ClickAt(5,EButton::AdviceApply);Type(12,EKeys::Z);Type(18,EKeys::Y);Input(Dt);
        if (F==10) Check(!Desk.bOpen && Undo.Num()==1 && Survey.Pass() && Map.Cost(Pieces)==22,TEXT("click confirms proposal"));
        if (F==16) Check(Pieces==Map.Initial && Undo.IsEmpty(),TEXT("one undo restores gaps and materials"));
        if (F==22)
        {
            Check(Survey.Pass() && Redo.IsEmpty(),TEXT("one redo restores support set"));
            Select(1);Next();
        }
        break;
    case 4:
        ClickAt(5,EButton::Advice);Input(Dt);
        if (F>=10 && Desk.bSorted)
        {
            Check(!Desk.CanUse() && !Desk.Set.PassCount && Desk.Set.MatchingCount==64,TEXT("no pass with initial supports"));
            Capture(TEXT("03-NoRoute"));Next();
        }
        break;
    case 5:
        Type(5,EKeys::Escape);Input(Dt);
        if (F==10)
        {
            Check(!Desk.bOpen && !bQuit && Pieces==Map.Initial,TEXT("Esc dismisses without editing"));
            Select(3);
            Next();
        }
        break;
    case 6:
        Type(5,EKeys::B);Type(10,EKeys::Tab);Type(14,EKeys::B);Input(Dt);
        if (F==17)
        {
            Check(!Desk.bOpen && H.Advisor->GetSearchState()==ESpanSearchState::Cancelled && Pieces==Map.Initial,
                TEXT("switch and cancel in-flight work"));
            Next();
        }
        break;
    case 7:
        Type(4,EKeys::B);ClickAt(10,EButton::AdviceReference);Input(Dt);
        if (F==21) Capture(TEXT("04-Progress"));
        if (F>25 && Desk.bSorted)
        {
            Check(Desk.bReference && Desk.Set.Choices.Num()==4 && Desk.Set.AffordablePassCount==44 &&
                Desk.Selected().Cost==130 && Desk.Selected().Mask==26,TEXT("four-way frontier at stage four"));
            Check(Pieces==Map.Initial && H.Bridge->GetRevision()==Desk.Bridge && H.Latch->GetRevision()==Desk.Latch,
                TEXT("exploring is side-effect free"));
            Capture(TEXT("05-Compare"));
            Next();
        }
        break;
    case 8:
        Type(5,EKeys::Left);Type(13,EKeys::Right);ClickAt(20,EButton::Offer2);
        Type(27,EKeys::P);ClickAt(34,EButton::AdviceClear);ClickAt(43,EButton::DemoWood);
        ClickAt(53,EButton::Bay4);Type(64,EKeys::Enter);Type(71,EKeys::V);ClickAt(78,EButton::DemoSteel);ClickAt(86,EButton::DemoWood);Type(94,EKeys::A);
        Input(Dt);
        if (F==9)
        {
            Check(Desk.Selected().Mask==189 && Desk.Selected().Cost==151,TEXT("left wraps to least peak"));
            Capture(TEXT("06-Margin"));
        }
        if (F==17) Check(Desk.Index==0,TEXT("right wraps to lowest cost"));
        if (F==24) Check(Desk.Index==2 && Desk.Selected().Cost==144,TEXT("click another choice"));
        if (F==31) Check(Desk.Set.MatchingCount==1 && Desk.Selected().Cost==144,TEXT("freeze all materials"));
        if (F==38) Check(Desk.Set.MatchingCount==256 && Desk.Selected().Cost==130,TEXT("clear all locks"));
        if (F==49)
        {
            Check(Desk.Selected().Mask==227 && Desk.Selected().CriticalId==405 && Desk.CanUse(),TEXT("teaching case timber succeeds"));
            Capture(TEXT("07-Wood"));
        }
        if (F==60)
        {
            Check(Desk.Selected().Mask==243 && Desk.Selected().CriticalId==304 && !Desk.CanUse() &&
                Desk.Selected().PeakRatio>1.11,TEXT("upgrading bay 5 overloads bay 4"));
            Capture(TEXT("08-Steel"));
        }
        if (F==68) Check(Desk.bOpen && Pieces==Map.Initial,TEXT("unsafe advice never applied"));
        if (F==75) Check(Desk.Selected().Mask==227 && Desk.CanUse(),TEXT("V restores example"));
        if (F==82) Check(!Desk.CanUse() && Desk.Selected().Mask==243,TEXT("direct switch to over-capacity steel"));
        if (F==90) Check(Desk.CanUse() && Desk.Selected().Mask==227,TEXT("direct switch back to timber"));
        if (F==98)
        {
            Check(Desk.CanUse() && Desk.Index==0 && Desk.Selected().Mask==26,TEXT("A recovers the full set"));
            Next();
        }
        break;
    case 9:
        Type(6,EKeys::Enter);Type(14,EKeys::Z);Type(22,EKeys::Y);Type(32,EKeys::SpaceBar);
        Input(Dt);
        if (F==10)
        {
            Check(Undo.Num()==1 && Map.Cost(Pieces)==130 && Survey.Pass(),TEXT("minimum cost applied in one edit"));
            Capture(TEXT("09-Applied"));
        }
        if (F==18) Check(Pieces==Map.Initial && !Survey.bConnected,TEXT("revert all 8 bays and support layout"));
        if (F==27) Check(Map.Cost(Pieces)==130 && Survey.Pass(),TEXT("restore minimum"));
        if (F>=32) Advance(.095);
        if (F==36) Check(Phase==EFlow::Drive,TEXT("UE space starts actual truck"));
        if (F>40 && Phase==EFlow::Delivered)
        {
            Check(FMath::Abs(Survey.Peak-PeakSoFar)<1.e-9 && PeakSoFar>.99 && H.Progress->Best[3]==130,
                TEXT("forecast agrees with complete truck run"));
            Capture(TEXT("10-Delivered"));Next();
        }
        break;
    case 10:
        if (F==10) Select(0);
        Type(16,EKeys::B);Type(22,EKeys::Tab);Input(Dt);
        if (F>25 && Desk.bSorted){Map.Configure(H.Bridge,Pieces);Next();}
        break;
    case 11:
        Type(4,EKeys::Enter);Input(Dt);
        if (F>=12)
        {
            Check(!Desk.bOpen && Undo.IsEmpty() && Pieces==Map.Initial,TEXT("stale bridge rejects an otherwise valid choice"));
            return true;
        }
        break;
    }
    return false;
}
}
