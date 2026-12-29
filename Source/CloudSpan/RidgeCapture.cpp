#include "RidgeSession.h"
#include "RidgeArt.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "HAL/PlatformTime.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace Ridge
{
void FSession::Check(bool Ok,const FString& Name)
{
    ++TrialCount;
    if (!Ok){bBad=true;UE_LOG(LogTemp,Error,TEXT("CLOUDSPAN_ACTION_FAIL %s"),*Name);}
    Events+=FString::Printf(TEXT("%d,check,%s,%d\n"),H.Frame,*Name,int(Ok));
}
void FSession::Track(const FString& Kind)
{
    Events+=FString::Printf(TEXT("%d,%s\n"),H.Frame,*Kind);
}
void FSession::Capture(const FString& Name)
{
    const FString File=H.Out/(Name+TEXT(".png"));
    ExpectedShots.Add(File);
    FScreenshotRequest::RequestScreenshot(File,false,false,false);
}

// Replay through the same screen-space hit testing, placement, edit and delivery functions as hands-on play.
bool FSession::CheckActions()
{
    auto Touch=[&](int32 K){PickPoint(Project(Marker(K)));Click();};
    Select(0); bHeat=false;
    Clear();Tool=Brace;
    Check(H.Latch->PickWorld(PC,Project(Map.Pos(1)),-1,{},Map.Part(Brace),Row,{1},false,{})==1,TEXT("world projection end"));
    Check(H.Latch->PickWorld(PC,Project(Map.Pos(1)),-1,{},Map.Part(Deck),0,{1},false,{})<0,TEXT("world pick excludes existing beam"));
    CheckSave();
    Touch(Row);Check(Start==Row,TEXT("screen choose start"));
    PickPoint(Project(Marker(1)));
    Check(bHasPreview && Proposed.bReady && Pieces.Num()==4,TEXT("hover does not build"));
    const double Promised=Proposed.Peak;
    Click();
    Check(Pieces.Num()==5 && FMath::Abs(Promised-Survey.Peak)<1.e-9,TEXT("preview equals built"));
    Touch(Row+Map.N);Touch(Map.N-1);
    Check(Pieces.Num()==6 && Survey.Pass(),TEXT("manual level one"));
    Dispatch(EButton::Undo);Check(Pieces.Num()==5,TEXT("undo"));
    Dispatch(EButton::Redo);Check(Pieces.Num()==6,TEXT("redo"));
    Dispatch(EButton::CutTool);
    PickPoint((Project(Marker(1))+Project(Marker(Row)))*.5);
    const int32 Predicted=Cut.Breaks.Num();
    Check(Predicted>0 && Pieces.Num()==6,TEXT("cut preview"));
    Click();
    Check(Pieces.Num()==6-Predicted,TEXT("cut commit"));
    Dispatch(EButton::Undo);
    Dispatch(EButton::SteelTool);Touch(0);PickPoint(Project(Marker(1)));
    Check(bOver,TEXT("budget hint"));
    Click();Check(Pieces==Map.Solution,TEXT("budget blocked"));
    Dispatch(EButton::Reset);Dispatch(EButton::Tip);
    Check(bGuide && Hint.A>=0,TEXT("guide"));
    FString DriveRows=TEXT("stage,span_m,mass_kg,lateral_ratio,design,hz,spent,budget,last_station,predicted_first,actual_peak,predicted_intact_peak,first_broken,lost_members,vehicle_fell,delivered\n");
    auto Record=[&](const TCHAR* Name,int32 Rate)
    {
        DriveRows+=FString::Printf(TEXT("%d,%d,%.0f,%.3f,%s,%d,%d,%d,%d,%d,%.10f,%.10f,%d,%d,%d,%d\n"),
            Map.Level+1,4*Map.N,Map.Mass,Map.Wind,Name,Rate,Map.Cost(Pieces),Map.Budget,Step,Survey.FirstUnsafe,PeakSoFar,
            Survey.Peak,FirstBroken,Falls.Breaks.Num(),int(bVanFalls),int(Phase==EFlow::Delivered));
    };
    FString JointRows=TEXT("stage,joint,x_cm,y_cm,z_cm,fixed\n");
    FString PartRows=TEXT("stage,member,joint_a,joint_b,material,cost,max_ratio\n");
    for (int32 L=0;L<Stages;++L)
    {
        Select(L);
        if (L>0)
        {
            BeginDrive();Check(Phase==EFlow::Build,TEXT("gap cannot start"));
        }
        // Build every missing bay and upgrade from a sequence of cursor hits, including skewed supports.
        for (const auto& Piece:Map.Solution)
        {
            if (Pieces.Contains(Piece)) continue;
            Dispatch(EButton(int32(EButton::BraceTool)+Piece.Tool));
            Touch(Piece.A);Touch(Piece.B);
            Check(Pieces.Contains(Piece),FString::Printf(TEXT("place stage%d id%d"),L+1,Piece.Id()));
        }
        Check(Survey.Pass(),TEXT("assembled route"));
        for (const auto& J:Map.Joints)
            JointRows+=FString::Printf(TEXT("%d,%d,%.4f,%.4f,%.4f,%d\n"),L+1,J.Id,J.Position.X,J.Position.Y,J.Position.Z,int(J.bFixed));
        for (const auto& Item:Pieces)
            PartRows+=FString::Printf(TEXT("%d,%d,%d,%d,%s,%d,%.10f\n"),L+1,Item.Id(),Item.A,Item.B,
                Item.Tool==Brace?TEXT("brace"):Item.Tool==Girder?TEXT("steel"):TEXT("timber"),Map.Price(Item),Survey.MaxById.FindRef(Item.Id()));
        for (int32 Rate : {15,30,60,120})
        {
            Refresh();BeginDrive();
            for (int32 K=0;K<Rate*15 && Phase==EFlow::Drive;++K) Advance(K%39==7?.18:1./Rate);
            Record(TEXT("reference"),Rate);
            Check(Phase==EFlow::Delivered && FMath::Abs(PeakSoFar-Survey.Peak)<1.e-9,
                FString::Printf(TEXT("drive stage%d hz%d"),L+1,Rate));
        }
        FPlan Bare=Map.Solution;
        Bare.RemoveAll([](const FPiece& B){return B.Tool==Brace;});
        for (auto& Piece:Bare) Piece.Tool=Deck;
        Edit(Bare);
        for (int32 Rate : {15,30,60,120})
        {
            Refresh();BeginDrive();
            for (int32 K=0;K<Rate*15 && Phase==EFlow::Drive;++K) Advance(K%13==8?.20:1./Rate);
            Record(TEXT("timber"),Rate);
            Check(Phase==EFlow::Crash && Step==Survey.FirstUnsafe && !Falls.Breaks.IsEmpty() && FirstBroken==Falls.Breaks[0].Id,
                FString::Printf(TEXT("fail stage%d hz%d"),L+1,Rate));
        }
    }
    auto WriteTrace=[&](const FString& Filename,const FString& Data)
    {
        Check(FFileHelper::SaveStringToFile(Data,*(H.Out/Filename),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM),
            TEXT("export ")+Filename);
    };
    WriteTrace(TEXT("Crossings.csv"),DriveRows);
    WriteTrace(TEXT("Joints.csv"),JointRows);
    WriteTrace(TEXT("Designs.csv"),PartRows);
    Select(0);
    return !bBad;
}

void FSession::Auto(double Dt)
{
    const int32 F=H.Frame;
    auto Finish=[&]()
    {
        for (const FString& Path:ExpectedShots)
            if (IFileManager::Get().FileSize(*Path)<2048){bBad=true;UE_LOG(LogTemp,Error,TEXT("Missing image: %s"),*Path);}
        if (!FFileHelper::SaveStringToFile(Events,*(H.Out/TEXT("Events.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            bBad=true;
        UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_REPLAY frames=%d screenshots=%d actions=%d"),F,ExpectedShots.Num(),TrialCount);
        H.Finish(!bBad);
    };
    if (H.Run.StartsWith(TEXT("Trail")))
    {
        if (F>=860) Finish();
        return;
    }
    if (H.Run==TEXT("Perf"))
    {
        const double Mark=FPlatformTime::Seconds();
        const double Millis=(Mark-PreviousStamp)*1000.;
        PreviousStamp=Mark;
        if (F==6)
        {
            Select(3); Edit(Map.Solution); bHeat=true;
            PerfRows=TEXT("scene,width,height,count,mean_ms,median_ms,p95_ms,p99_ms,max_ms,throughput_fps\n");
            PerfRaw=TEXT("scene,frame,wall_ms\n");
        }
        auto Interval=[&](const TCHAR* Label,int32 Begin)
        {
            constexpr int32 Count=400;
            const int32 T=F-Begin;
            if (T>0 && T<=Count)
            {
                Timings.Add(Millis);
                PerfRaw+=FString::Printf(TEXT("%s,%d,%.6f\n"),Label,T,Millis);
            }
            if (T!=Count) return;
            Timings.Sort();
            double Sum=0.;
            for (const double MS:Timings) Sum+=MS;
            int32 W=0,Ht=0;
            PC->GetViewportSize(W,Ht);
            const FString Line=FString::Printf(TEXT("%s,%d,%d,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.2f"),
                Label,W,Ht,Count,Sum/Count,(Timings[199]+Timings[200])*.5,Timings[379],Timings[395],
                Timings.Last(),1000.*Count/Sum);
            PerfRows+=Line+TEXT("\n");
            UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_WALL %s"),*Line);
            Timings.Reset();
        };
        Interval(TEXT("build"),120);
        Interval(TEXT("edit"),555);
        Interval(TEXT("drive"),1000);
        if (F>=555 && F<955 && (F-555)%20==0)
        {
            // Alternate wood/steel substitutions. Trigger exactly one full sweep per 20 frames.
            Clear();
            Start=((F-555)/20)%Map.N;
            Hover=Start+1;
            Tool=(Start==0 || Start==Map.N-1)?Girder:Deck;
            PreviewChange();
            Check(bHasPreview && Proposed.bReady,TEXT("timed hover"));
        }
        if (F==960) {Clear();Tool=Brace;BeginDrive();}
        if (F>=960 && F<1400) Advance(Dt);
        if (F==1403)
        {
            Check(Phase==EFlow::Drive && Step>360,TEXT("timed crossing"));
            Check(FFileHelper::SaveStringToFile(PerfRows,*(H.Out/TEXT("Frames.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM),TEXT("write timings"));
            Check(FFileHelper::SaveStringToFile(PerfRaw,*(H.Out/TEXT("FrameSamples.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM),TEXT("write wall samples"));
            Finish();
        }
        return;
    }
    if (H.Run==TEXT("InputTest"))
    {
        // Dispatch real UE key presses without changing the system cursor or sending OS input.
        auto Type=[&](int32 Frame,FKey Key,int32 Hold=1)
        {
            if (F==Frame || F==Frame+Hold)
            {
                FInputKeyEventArgs Args;
                Args.Key=Key; Args.Event=F==Frame?IE_Pressed:IE_Released; Args.AmountDepressed=F==Frame?1.f:0.f;
                Args.InputDevice=FInputDeviceId::CreateFromInternalId(0);
                Args.Viewport=PC->GetWorld()->GetGameViewport()->Viewport;
                PC->InputKey(Args);
            }
        };
        if (F<106)
        {
            Type(8,EKeys::H);Type(13,EKeys::Enter);Type(18,EKeys::SpaceBar);Type(24,EKeys::R);Type(31,EKeys::Z);
            if (F==38) ReplayCursor=Project(Marker(Row));
            if (F==46) ReplayCursor=Project(Marker(1));
            if (F==53) ReplayCursor=Project(Marker(Row+Map.N));
            if (F==59) ReplayCursor=Project(Marker(Map.N-1));
            auto OverButton=[&](EButton ButtonId)
            {
                const FClickRect* Hot=Buttons.FindByPredicate([&](const FClickRect& B){return B.Action==ButtonId;});
                if (Hot) ReplayCursor=(Hot->Min+Hot->Max)*(.5*Scale);
                Check(Hot!=nullptr,TEXT("active UI hit target"));
            };
            if (F==66) OverButton(EButton::Undo);
            if (F==72) OverButton(EButton::Redo);
            if (F==78) OverButton(EButton::Go);
            if (F==84) OverButton(EButton::Go);
            if (F==93) ReplayCursor=Project(Marker(Row));
            Type(40,EKeys::LeftMouseButton,9);
            for (int32 AtFrame : {54,60,67,73,79,85,94,101}) Type(AtFrame,EKeys::LeftMouseButton);
            Type(88,EKeys::R);Type(91,EKeys::F1);Type(96,EKeys::Escape);Type(98,EKeys::C);
            Input(Dt);
            if (!bPaused && !bHelp && !bQuit) Advance(Dt);
            if (F==12) Check(bHeat,TEXT("UE H"));
            if (F==17) Check(Survey.Pass(),TEXT("UE Enter"));
            if (F==22) Check(Phase==EFlow::Drive,TEXT("UE Space"));
            if (F==28) Check(Phase==EFlow::Build,TEXT("UE R"));
            if (F==36) Check(Pieces==Map.Initial,TEXT("UE Z"));
            if (F==44) Check(bDrag && Start==Row,TEXT("UE left press starts drag"));
            if (F==48) Check(bDrag && bHasPreview && Pieces.Num()==4,TEXT("UE drag preview"));
            if (F==52) Check(!bDrag && Pieces.Num()==5,TEXT("UE release builds"));
            if (F==64) Check(Pieces.Num()==6 && Survey.Pass(),TEXT("UE two clicks build"));
            if (F==71) Check(Pieces.Num()==5,TEXT("HUD undo"));
            if (F==77) Check(Pieces.Num()==6,TEXT("HUD redo"));
            if (F==83) Check(Phase==EFlow::Drive,TEXT("HUD starts van"));
            if (F==87) Check(bPaused,TEXT("HUD pause"));
            if (F==95) Check(bHelp && Start<0,TEXT("modal blocks underlying pick"));
            if (F==105) Check(bFollow && Start<0,TEXT("no hidden edits in close up"));
        }
        if (F==106) Select(0);
        if (F==112) CheckActions();
        if (F==113)
        {
            ReplayCursor=P(-900,-900);
            Edit(Map.Solution);
        }
        if (F>=114)
        {
            // Keep key events on their normal frame boundary during possession changes.
            Type(115,EKeys::F2); Type(121,EKeys::G); Type(126,EKeys::One); Type(130,EKeys::C);
            Type(138,EKeys::D,24); Type(149,EKeys::SpaceBar); Type(165,EKeys::R); Type(170,EKeys::Two);
            Type(175,EKeys::Escape); Type(184,EKeys::LeftMouseButton); Type(190,EKeys::F2);
            if (F==182)
            {
                Check(!bHelp && !bQuit && !bHide && Phase==EFlow::Build,TEXT("back in interactive build mode"));
                Capture(TEXT("AfterTrial"));
            }
            if (F==188) Capture(TEXT("FromTrialButton"));
            if (F==183)
            {
                const auto* Hot=Buttons.FindByPredicate([](const FClickRect& B){return B.Action==EButton::Trail;});
                Check(Hot!=nullptr,TEXT("HUD trial hit target"));
                if (Hot) ReplayCursor=(Hot->Min+Hot->Max)*(.5*Scale);
            }
            if (Trial.bOn) TrailTick(Dt);
            else Input(Dt);
            if (F==119) Check(Trial.bOn && Trial.bFrail && H.Walker && PC->GetPawn()==H.Walker.Get(),TEXT("UE F2 possess"));
            if (F==124) Check(Trial.bAuto,TEXT("UE G enable assist"));
            if (F==129) Check(!Trial.bFrail && Trial.Danger.IsEmpty(),TEXT("UE 1 reinforced"));
            if (F==134) Check(Trial.bFar,TEXT("UE C wide view"));
            if (F==148) Check(H.Walker && H.Walker->GetActorLocation().X>-970.,TEXT("UE D moves character"));
            if (F==157) Check(Trial.JumpCount==1 && H.Walker && H.Walker->GetVelocity().Z>0.,TEXT("UE space jump"));
            if (F==168) Check(Trial.JumpCount==0 && H.Walker && H.Walker->GetActorLocation().X<-980.,TEXT("UE R respawn"));
            if (F==173) Check(Trial.bFrail && Trial.Danger.Num()==2,TEXT("UE 2 frail"));
            if (F==180) Check(!Trial.bOn && !H.Walker && Pieces==Map.Solution && Survey.Pass(),TEXT("UE escape preserves bridge"));
            if (F==188) Check(Trial.bOn && Trial.bFrail,TEXT("HUD enters trial"));
            if (F==194) Check(!Trial.bOn && !PC->GetPawn() && Pieces==Map.Solution,TEXT("UE F2 returns"));
        }
        if (F==196) Finish();
        return;
    }
    if (H.Run==TEXT("Shots"))
    {
        if (F==15) Capture(TEXT("01-Build"));
        if (F==19){bHeat=true;bDirty=true;}
        if (F==22) Capture(TEXT("02-Before"));
        if (F==25){Start=Row; Hover=1;PreviewChange();}
        if (F==28) Capture(TEXT("03-Snap"));
        if (F==31)
        {
            Clear();BeginDrive();Advance(2.3);Advance(.59);
            Check(Phase==EFlow::Crash && Step==Survey.FirstUnsafe,TEXT("failure"));
        }
        if (F==34) Capture(TEXT("04-Failure"));
        if (F==37){Refresh();Edit(Map.Solution);}
        if (F==40) Capture(TEXT("05-After"));
        if (F==43){Tool=Eraser;Target=Key(1,Row);PreviewChange();}
        if (F==46) Capture(TEXT("06-Remove"));
        if (F==49){Clear();Tool=Brace;bHeat=false;BeginDrive();Advance((Map.Half()+Approach)/Speed);}
        if (F==52) Capture(TEXT("07-Crossing"));
        if (F==55){bHide=true;Zoom=.85;Azimuth=-17;Elevation=11;}
        if (F==58) Capture(TEXT("08-Valley"));
        if (F==61){bFollow=true;Camera(0.);}
        if (F==64) Capture(TEXT("09-Van"));
        if (F==67){bHide=false;Select(1);Edit(Map.Solution);BeginDrive();Advance(3.1);}
        if (F==70) Capture(TEXT("10-Autumn"));
        if (F==73){Select(2);Edit(Map.Solution);bHeat=true;}
        if (F==76) Capture(TEXT("11-Wind"));
        if (F==79){Select(3);Edit(Map.Solution);bHeat=false;BeginDrive();Advance(4.2);}
        if (F==82) Capture(TEXT("12-Sunset"));
        if (F==85){Advance(15.);Advance(.71);Check(Phase==EFlow::Delivered,TEXT("final delivery"));}
        if (F==88) Capture(TEXT("13-Delivered"));
        if (F==91){Select(0);bHelp=true;}
        if (F==94) Capture(TEXT("14-Help"));
        if (F==97){bHelp=false;Tool=Eraser;Target=Key(0,1);PreviewChange();Check(Cut.Breaks.Num()==4,TEXT("deck loss propagates"));}
        if (F==100) Capture(TEXT("15-Cascade"));
        if (F==103){Select(3);Edit(Map.Solution);bHide=true;bHeat=false;BeginDrive();Advance(3.76);Elevation=12.;Azimuth=-23.;Zoom=.82;}
        if (F==106) Capture(TEXT("16-Skyline"));
        if (F==112) Finish();
        return;
    }
    if (H.Run==TEXT("Movie"))
    {
        // Fixed 30 Hz. Frame indices in Events.csv include the 12-frame warm-up.
        const int32 K=F-12;
        if (K<0) return;
        if (K==25){Dispatch(EButton::Heat);Cue(0,.39f);}
        if (K==66) BeginDrive();
        if (K==151){Refresh();Dispatch(EButton::Tip);}
        if (K==164 || K==214)
        {
            PickPoint(Project(Marker(K==164?Row:Row+Map.N)));
            Click();
        }
        if (K==176 || K==226) PickPoint(Project(Marker(K==176?1:Map.N-1)));
        if (K==200 || K==250) Click();
        if (K==271){bHeat=false;BeginDrive();Check(Survey.Pass(),TEXT("film built bridge"));}
        if (K==306) bFollow=true;
        if (K==362) bFollow=false;
        if (K==451){Select(1);Edit(Map.Solution);BeginDrive();Advance(2.5);bHide=true;}
        if (K==521){Select(2);Edit(Map.Solution);BeginDrive();Advance(2.24);bHeat=true;bHide=false;}
        if (K==591){Select(3);Edit(Map.Solution);BeginDrive();Advance(3.10);bHeat=false;bHide=true;}
        if (K==691) bHide=false;
        if (K>=0 && K<780)
        {
            Advance(Dt);
            if (K>=451 && K<691) Azimuth-=Dt*5.;
            Capture(FString::Printf(TEXT("Frame%04d"),K));
        }
        if (K==785){Check(Phase==EFlow::Delivered,TEXT("film delivered"));Finish();}
        return;
    }
    if (F==10) H.Finish(false);
}
} // namespace Ridge
