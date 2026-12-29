#include "RidgeSession.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"

namespace Ridge
{
void FSession::Notify(const FString& Message,double Seconds)
{
    Toast=Message;
    ToastUntil=Now+Seconds;
}
void FSession::Clear()
{
    Hover=Target=Start=LastGhost=-1;
    bDrag=bHasPreview=bReplace=bOver=false;
    PriceChange=0;
    Fit=FTLFit();
    Proposed=FSurvey();
    Cut=FSpanForecast();
    NewPiece=FPiece();
    Reason.Reset();
    bDirty=true;
}
void FSession::Refresh()
{
    Phase=EFlow::Build;
    Clear();
    bVanFalls=false; bPaused=false; bFollow=false;
    Age=0.; Travel=0.; Step=0;FirstBroken=-1; PeakSoFar=0.;
    Falls=FSpanForecast();
    if (!H.Latch->Restore(Map.Sockets,Map.Links(Pieces))) {Notify(TEXT("接点数据冲突"));return;}
    Survey=Map.Survey(H.Bridge,Pieces);
    Live=Survey.Rest;
    if (!Survey.bReady) Notify(TEXT("方案数据异常，请撤销最近一次改动"));
    if (bGuide) Suggest();
}
void FSession::Edit(const FPlan& Plan)
{
    if (Plan==Pieces) {Clear();return;}
    Undo.Add(Pieces);
    if (Undo.Num()>64) Undo.RemoveAt(0);
    Redo.Reset();
    Pieces=Plan;
    Refresh();
    Persist();
}
void FSession::History(bool Reverse)
{
    if (Phase!=EFlow::Build) {Refresh();return;}
    auto& From=Reverse?Redo:Undo;
    auto& To=Reverse?Undo:Redo;
    if (!From.Num()){Notify(Reverse?TEXT("没有可重做的步骤"):TEXT("还没有改动"));return;}
    To.Add(Pieces); Pieces=From.Pop();
    Refresh();Persist();
    Cue(0,.42f,Reverse?1.18f:.76f);
    Notify(Reverse?TEXT("已重做"):TEXT("已撤销"),.75);
}
void FSession::Suggest()
{
    Hint=FPiece();
    if (Survey.Pass()){bGuide=false;Notify(TEXT("当前方案可以通车"));return;}
    for (const FPiece& Part:Map.Solution)
    {
        const int32 I=FRoute::Find(Pieces,Part.Id());
        if (I>=0 && (Part.Tool==Pieces[I].Tool || (Part.Tool==Deck && Pieces[I].Tool==Girder))) continue;
        const int32 Delta=Map.Price(Part)-(I>=0?Map.Price(Pieces[I]):0);
        if (Map.Cost(Pieces)+Delta>Map.Budget)
        {
            // Try a reversible change of deck material before suggesting any dismantling.
            for (const FPiece& Spare:Pieces)
            {
                const int32 Slot=FRoute::Find(Map.Solution,Spare.Id());
                if (Spare.Tool==Girder && Slot>=0 && Map.Solution[Slot].Tool==Deck)
                {
                    Hint=Map.Solution[Slot]; Tool=Deck; return;
                }
            }
            for (const FPiece& Spare:Pieces) if (FRoute::Find(Map.Solution,Spare.Id())<0)
            {
                Hint=Spare; Tool=Eraser; return;
            }
        }
        Hint=Part;
        Tool=Hint.Tool;
        return;
    }
    for (const FPiece& Part:Pieces)
    {
        const int32 I=FRoute::Find(Map.Solution,Part.Id());
        if (I<0 || Part.Tool!=Map.Solution[I].Tool){Hint=Part;Tool=I<0?Eraser:Map.Solution[I].Tool;return;}
    }
    bGuide=false;
}

void FSession::Dispatch(EButton What)
{
    switch (What)
    {
    case EButton::Trail: BeginTrail(true);return;
    case EButton::Help: bHelp=!bHelp; bQuit=false; Clear();return;
    case EButton::Close: bHelp=bQuit=false;return;
    case EButton::Quit:
        if (!bQuit){bHelp=false;bQuit=true;Clear();return;}
        if (!bCapture) UKismetSystemLibrary::QuitGame(&H,PC,EQuitPreference::Quit,false);
        return;
    case EButton::Mute:
        H.Progress->bMuted=!H.Progress->bMuted;Ambience();Persist();
        Notify(H.Progress->bMuted?TEXT("已静音"):TEXT("声音已开启"),.8);return;
    case EButton::Next:case EButton::Prev:
        Select((Map.Level+(What==EButton::Next?1:Stages-1))%Stages);Persist();Cue(0,.48f);return;
    case EButton::Retry: Refresh();ToastUntil=0;return;
    case EButton::Reset:
        if (Phase!=EFlow::Build) Refresh();
        bGuide=false; Edit(Map.Initial);Notify(TEXT("已回到初始方案，可撤销"));return;
    case EButton::Plan:
        if (Phase!=EFlow::Build) Refresh();
        bGuide=false; Edit(Map.Solution);Notify(TEXT("已装配参考方案，可撤销"));Cue(1,.55f);return;
    case EButton::Camera: bFollow=!bFollow;Clear();return;
    case EButton::Undo: case EButton::Redo: History(What==EButton::Redo);return;
    case EButton::Heat: bHeat=!bHeat;bDirty=true;return;
    case EButton::Go:
        if (Phase==EFlow::Build) BeginDrive();
        else if (Phase==EFlow::Drive) bPaused=!bPaused;
        else if (Phase==EFlow::Crash) Refresh();
        else Dispatch(EButton::Next);
        return;
    case EButton::Speed: PlayRate=PlayRate==1.?.25:PlayRate==.25?2.:1.;return;
    default:break;
    }
    if (Phase!=EFlow::Build) return;
    if (What>=EButton::BraceTool && What<=EButton::CutTool)
    {
        Clear();bFollow=false;bGuide=false;
        Tool=int32(What)-int32(EButton::BraceTool);
        Cue(0,.27f,1.3f);
        ToastUntil=0;
    }
    if (What==EButton::Tip)
    {
        bGuide=!bGuide;
        Clear();bFollow=false;ToastUntil=0.;
        if (bGuide) Suggest();
    }
}
void FSession::BeginDrive()
{
    if (!Survey.bReady){Notify(TEXT("无法计算，请检查接点"));return;}
    if (Survey.Gap>=0){Notify(TEXT("桥面有缺口，先用木桥面或钢桥面补齐"));return;}
    if (Survey.Rest.DetachedIds.Num()){Notify(TEXT("有悬空支撑，请接到桥面或桥台"));return;}
    Clear();
    Phase=EFlow::Drive;
    bPaused=false;Age=0;Travel=0;PeakSoFar=Survey.Rest.PeakRatio;
    Step=0; ToastUntil=0.; Live=Survey.Rest; bGuide=false;
    Cue(0,.43f,.82f);
    if (!Live.bSafe) BreakAt(TruckX());
}

void FSession::BreakAt(double VehicleX)
{
    FirstBroken=Live.CriticalId;
    const auto Loads=Map.Loads(VehicleX);
    if (!H.Bridge->ApplyFailure(H.Bridge->GetRevision(),-1,Loads,64,Falls))
    {
        bBad=true;
        UE_LOG(LogTemp,Error,TEXT("CLOUDSPAN_COLLAPSE %s"),*Falls.Error);
        Refresh();
        Notify(TEXT("无法完成连锁计算，已还原"));
        return;
    }
    for (auto& B:Falls.Breaks) H.Latch->Release(B.Id);
    bVanFalls=Falls.DroppedLoadIndices.Num()>0;
    Live=Falls.Remaining;
    Phase=EFlow::Crash;Age=0.;bDirty=true;
    Cue(2,.64f,.83f);
    UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_BREAK stage=%d station=%d predicted=%d first=%d lost=%d vehicle=%d"),
        Map.Level+1,Step,Survey.FirstUnsafe,FirstBroken,Falls.Breaks.Num(),int(bVanFalls));
}
void FSession::Advance(double Dt)
{
    Age+=Dt;
    if (Phase!=EFlow::Drive) return;
    const double Goal=FMath::Min(Travel+Dt*Speed,Station*Map.EndStep());
    const int32 Until=FMath::Min(Map.EndStep(),FMath::FloorToInt((Goal+1.e-7)/Station));
    while (Step<Until)
    {
        ++Step;
        const double X0=Map.XAt(Step);
        Live=H.Bridge->Evaluate(Map.Loads(X0));
        bDirty=true;
        if (!Live.bValid)
        {
            bBad=true;Refresh();Notify(TEXT("荷载数据异常，已还原"));return;
        }
        PeakSoFar=FMath::Max(PeakSoFar,Live.PeakRatio);
        if (!Live.bSafe)
        {
            Travel=Step*Station;
            BreakAt(X0);
            return;
        }
    }
    Travel=Goal;
    if (Step==Map.EndStep())
    {
        Phase=EFlow::Delivered;Age=0.;
        int32& Best=H.Progress->Best[Map.Level];
        int32 Cost=Map.Cost(Pieces);
        if (!Best || Cost<Best) Best=Cost;
        Persist();Cue(3,.51f,1.12f);
        UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_DELIVERY stage=%d actual=%.8f forecast=%.8f spent=%d"),
            Map.Level+1,PeakSoFar,Survey.Peak,Cost);
    }
}

EButton FSession::Button(P Pt) const
{
    for (int32 I=Buttons.Num()-1;I>=0;--I) if (Buttons[I].Has(Pt)) return Buttons[I].Action;
    return EButton::None;
}
void FSession::PickPoint(P AtPos,int32 Cycle)
{
    Cursor=AtPos;
    OnButton=Button(Cursor/Scale);
    if (Phase!=EFlow::Build || bHelp || bQuit || bFollow || bHide) return;
    const int32 Prev=Hover,Old=Target;
    Hover=Target=-1;
    if (OnButton==EButton::None)
    {
        FTLPickRules Rules;
        Rules.RadiusPx=FMath::Max(21.,38.*Scale);
        Rules.ExitPx=Rules.RadiusPx*1.25;
        Rules.SwitchMarginPx=FMath::Max(5.,8.*Scale);
        Rules.Cycle=Cycle;
        if (Tool!=Eraser)
        {
            TArray<FTLScreenPoint> Points;
            for (const auto& Joint:Map.Joints)
            {
                if (Tool!=Brace && Joint.Id>=Row) continue;
                FTLScreenPoint S;
                S.Id=Joint.Id;
                S.Pixel=Project(Marker(Joint.Id));
                S.Depth=V::Dist(PC->PlayerCameraManager->GetCameraLocation(),Marker(Joint.Id));
                Points.Add(S);
            }
            Hover=H.Latch->Pick(Points,Cursor,Prev,Rules);
        }
        else
        {
            double Best=FMath::Max(14.,24.*Scale);
            for (const auto& Piece:Pieces)
            {
                const P U=Project(Marker(Piece.A)), W=Project(Marker(Piece.B)),D=W-U;
                const double T=FMath::Clamp(((Cursor-U)|D)/FMath::Max(1.,D.SizeSquared()),.05,.95);
                const double Gap=(U+D*T-Cursor).Size()-(Piece.Id()==Old?4.*Scale:0.);
                if (Gap<Best){Best=Gap;Target=Piece.Id();}
            }
        }
    }
    if (Prev!=Hover || Old!=Target) PreviewChange();
}

void FSession::PreviewChange()
{
    PriceChange=0; bDirty=true;
    bHasPreview=bReplace=bOver=false;
    Proposed=FSurvey();NewPiece=FPiece();Cut=FSpanForecast();Fit=FTLFit();
    Reason.Reset();
    FPlan Next=Pieces;
    if (Tool==Eraser)
    {
        if (Target<0) return;
        // Show the full static cascade before any removal. Construction scaffolds are released
        // for this check. Incoming traffic is assessed separately on the surviving structure.
        Cut=H.Bridge->Forecast(Target,{},64);
        if (!Cut.bComplete){Reason=TEXT("暂时无法计算拆除结果");return;}
        for (const FSpanBreak& B:Cut.Breaks) Next.RemoveAll([&](const FPiece& Item){return Item.Id()==B.Id;});

    }
    else
    {
        if (Hover<0 || Start<0 || Hover==Start) return;
        NewPiece=FPiece(Start,Hover,Tool);
        if (!Map.Allows(NewPiece))
        {
            Reason=Tool==Brace?TEXT("支撑只能连接同列或相邻列，至少一端在下排"):TEXT("桥面连接上排相邻两点");
            return;
        }
        const int32 I=FRoute::Find(Pieces,NewPiece.Id());
        if (I>=0 && Pieces[I].Tool==Tool){Reason=TEXT("这里已有同类构件");return;}
        if (I>=0){Next[I]=NewPiece; bReplace=true;}
        else
        {
            Fit=H.Latch->Preview(NewPiece.A,NewPiece.B,Map.Part(Tool),{});
            if (!Fit.IsValid()){Reason=TEXT("接口已满或距离不合适");return;}
            Next.Add(NewPiece);
        }
    }
    bHasPreview=true;
    PriceChange=Map.Cost(Next)-Map.Cost(Pieces);
    bOver=Map.Cost(Next)>Map.Budget;
    Proposed=Map.Survey(H.Preview,Next);
    if (bOver) Reason=TEXT("预算不足，拆掉多余构件可返还成本");
    if (!Proposed.bReady){bOver=true;Reason=TEXT("无法计算，请更换接点");}
}

void FSession::Click()
{
    if (OnButton!=EButton::None){Dispatch(OnButton);return;}
    if (Phase!=EFlow::Build || bHelp || bQuit || bFollow || bHide) return;
    if (Tool==Eraser)
    {
        if (!bHasPreview || Cut.Breaks.IsEmpty()) return;
        FPlan Next=Pieces;
        FSpanForecast Accepted;
        if (!H.Bridge->ApplyFailure(Cut.BasedOnRevision,Target,{},64,Accepted)){Clear();Notify(TEXT("结构已变化，重新选择"));return;}
        const int32 Num=Accepted.Breaks.Num();
        for (const auto& B:Accepted.Breaks) Next.RemoveAll([&](const FPiece& S){return S.Id()==B.Id;});
        Edit(Next);
        Notify(FString::Printf(TEXT("已回收 %d 件，Z 可撤销"),Num),1.);
        Cue(0,.54f,.64f);
        return;
    }
    if (Hover<0 || Hover==Start){Clear();return;}
    if (Start<0)
    {
        Start=Hover;ToastUntil=0;Cue(0,.45f);PreviewChange();return;
    }
    if (!bHasPreview || bOver)
    {
        Notify(Reason.IsEmpty()?TEXT("请选择另一个接点"):Reason,1.1);
        return;
    }
    FPlan Next=Pieces;
    if (bReplace)
    {
        const int32 Index=FRoute::Find(Pieces,NewPiece.Id());
        if (Index<0) {Clear();return;}
        Next[Index]=NewPiece;
    }
    else
    {
        const auto Accepted=H.Latch->Commit(NewPiece.Id(),Fit,Map.Part(Tool),{});
        if (!Accepted.IsValid()){Clear();Notify(TEXT("接点已变化，请重新选择"));return;}
        Next.Add(NewPiece);
    }
    ToastUntil=0;
    Edit(Next);
    Flash=Now;Cue(1,.62f,Tool==Brace?1.17f:.91f);
}
void FSession::Input(double Dt)
{
    auto Press=[&](FKey K){return PC->WasInputKeyJustPressed(K);};
    auto DownKey=[&](FKey K){return PC->IsInputKeyDown(K);};
    float MX=0,MY=0;
    const bool HasMouse=PC->GetMousePosition(MX,MY);
    P AtPos=HasMouse?P(MX,MY):P(-900,-900);
    if (H.Run==TEXT("InputTest")) AtPos=ReplayCursor;
    if (Press(EKeys::Escape))
    {
        if (bHelp || bQuit){bHelp=bQuit=false;return;}
        if (bHide){bHide=false;return;}
        if (Start>=0 || bFollow){Clear();bFollow=false;return;}
        if (Phase!=EFlow::Build){Refresh();return;}
        Dispatch(EButton::Quit);return;
    }
    if (Press(EKeys::F2) && !bQuit){Dispatch(EButton::Trail);return;}
    if (Press(EKeys::F1)) Dispatch(EButton::Help);
    if (Press(EKeys::F10)){bHide=!bHide; Clear();}
    if (Press(EKeys::M)) Dispatch(EButton::Mute);
    if (bHelp || bQuit)
    {
        Cursor=AtPos;
        OnButton=Button(Cursor/Scale);
        if (Press(EKeys::LeftMouseButton)) Dispatch(OnButton);
        if (Press(EKeys::Enter)) Dispatch(bQuit?EButton::Quit:EButton::Close);
        return;
    }
    if (Press(EKeys::Tab)) Dispatch(DownKey(EKeys::LeftShift)?EButton::Prev:EButton::Next);
    if (Press(EKeys::SpaceBar)) Dispatch(EButton::Go);
    if (Press(EKeys::R)) Dispatch(Phase==EFlow::Build?EButton::Reset:EButton::Retry);
    if (Press(EKeys::Enter)) Dispatch(EButton::Plan);
    if (Press(EKeys::H)) Dispatch(EButton::Heat);
    if (Press(EKeys::C)) Dispatch(EButton::Camera);
    if (Press(EKeys::F)) Dispatch(EButton::Speed);
    if (Press(EKeys::Z)) Dispatch(EButton::Undo);
    if (Press(EKeys::Y)) Dispatch(EButton::Redo);
    if (Press(EKeys::G)) Dispatch(EButton::Tip);
    if (Press(EKeys::One)) Dispatch(EButton::BraceTool);
    if (Press(EKeys::Two)) Dispatch(EButton::DeckTool);
    if (Press(EKeys::Three)) Dispatch(EButton::SteelTool);
    if (Press(EKeys::Four)) Dispatch(EButton::CutTool);
    if (Press(EKeys::RightMouseButton))
    {
        if (Start>=0 || bGuide){Clear();bGuide=false;}
        else Dispatch(Tool==Eraser?EButton::BraceTool:EButton::CutTool);
    }
    const double Hor=double(DownKey(EKeys::E))-double(DownKey(EKeys::Q));
    const double Ver=double(DownKey(EKeys::W))-double(DownKey(EKeys::S));
    Azimuth=FMath::Clamp(Azimuth+Hor*Dt*48.,-37.,37.);
    Elevation=FMath::Clamp(Elevation+Ver*Dt*25.,4.,30.);
    if (Press(EKeys::MouseScrollUp)) Zoom=FMath::Max(.55,Zoom-.075);
    if (Press(EKeys::MouseScrollDown)) Zoom=FMath::Min(1.24,Zoom+.075);
    if (Press(EKeys::Home)){Zoom=1;Azimuth=8.;Elevation=8.;bFollow=false;}
    PickPoint(AtPos,Press(EKeys::V)?1:0);
    if (Press(EKeys::LeftMouseButton))
    {
        const bool Begin=Phase==EFlow::Build && OnButton==EButton::None && Start<0 && Hover>=0 && Tool!=Eraser;
        DownPos=Cursor;
        Click();
        bDrag=Begin && Start>=0;
    }
    if (PC->WasInputKeyJustReleased(EKeys::LeftMouseButton))
    {
        if (bDrag && (DownPos-Cursor).Size()>12.*Scale && Hover>=0 && Start!=Hover && OnButton==EButton::None) Click();
        bDrag=false;
    }
}
} // namespace Ridge
