#pragma once
#include "SpanMode.h"

class UCanvas;
namespace Ridge
{
enum class EFlow : uint8 { Build,Drive,Crash,Delivered };
enum class EButton : uint8 { None,BraceTool,DeckTool,SteelTool,CutTool,Undo,Redo,Tip,Heat,Go,Prev,Next,Help,Mute,Camera,Retry,Reset,Plan,Close,Quit,Speed,Trail };
struct FClickRect
{
    EButton Action;
    P Min,Max;
    bool Has(P V0) const {return V0.X>=Min.X && V0.X<Max.X && V0.Y>=Min.Y && V0.Y<Max.Y;}
};
struct FTrail
{
    bool bOn=false,bFrail=true,bFar=false,bAuto=false,bWon=false,bLost=false,bWasAirborne=false,bHidden=false;
    int32 JumpCount=0;
    double Clock=0.,Focus=-1020.,View=0.,Gait=0.,Face=.24,Age=0.,JumpWindow=0.,Weight=0.,Peak=0.;
    FRoute Route;
    TArray<P> Danger;
    FString Trace;
    TWeakObjectPtr<AActor> Landing;
};
struct FSession
{
    ASpanMode& H;
    APlayerController* PC=nullptr;
    FRoute Map;
    FTrail Trial;
    bool BeginTrail(bool Frail);
    bool ResetTrail(bool Frail);
    void EndTrail();
    void TrailTick(double Dt);
    void DrawTrail();
    FPlan Pieces;
    TArray<FPlan> Undo,Redo;
    FSurvey Survey, Proposed;
    FSpanReport Live;
    FSpanForecast Falls,Cut;
    FTLFit Fit;
    FPiece NewPiece,Hint;
    TArray<FClickRect> Buttons;
    EButton OnButton=EButton::None;
    EFlow Phase=EFlow::Build;
    int32 Tool=Brace, Start=-1, Hover=-1, Target=-1,Step=0, FirstBroken=-1, LastGhost=-1;
    int32 PriceChange=0, TrialCount=0, ShotIndex=0;
    double Now=0., Travel=0., Age=0., ToastUntil=0., Flash=0., PlayRate=1., Scale=1., UiW=1600., UiH=900.;
    double Azimuth=10., Elevation=14., Zoom=1., Follow=0., PeakSoFar=0.;
    bool bHeat=false,bFollow=false,bHide=false,bHelp=false,bQuit=false,bPaused=false,bDirty=true;
    bool bGuide=false,bUseSave=false,bHasPreview=false,bReplace=false,bDrag=false,bOver=false,bBad=false;
    bool bVanFalls=false,bCapture=false,bReady=false;
    P Cursor=P(-500,-500),DownPos=P::ZeroVector;
    FString Toast,Reason;
    double PreviousStamp=0.;
    FString PerfRows,PerfRaw;
    P ReplayCursor=P(-900,-900);
    TArray<double> Timings;
    TArray<FString> ExpectedShots;
    FString Events;
    explicit FSession(ASpanMode& Mode):H(Mode){}
    void Init();
    void Tick(double Dt);
    void Select(int32 Level);
    void Persist();
    void Cue(int32 Index,float Volume=1.f,float Pitch=1.f);
    void Ambience();
    void Notify(const FString& Message,double Seconds=2.3);
    void Clear();
    void Refresh();
    void Edit(const FPlan& Plan);
    void History(bool Reverse);
    void Dispatch(EButton What);
    void BeginDrive();
    void Advance(double Dt);
    void BreakAt(double VehicleX);
    void Suggest();
    void PickPoint(P At,int32 Cycle=0);
    void PreviewChange();
    void Click();
    void Input(double Dt);
    void Camera(double Dt);
    void Rebuild();
    void Render();
    void RenderHUD(UCanvas* Canvas);
    void Auto(double Dt);
    void Capture(const FString& Name);
    bool CheckActions();
    void CheckSave();
    void Check(bool Ok,const FString& Name);
    P Project(V Pt) const;
    EButton Button(P Pt) const;
    V Marker(int32 Id) const;
    V Deformed(int32 Id) const;
    V CarPos(double X0) const;
    double TruckX() const {return -Map.Half()-Approach+Travel;}
    double At(int32 Id) const;
    const FSurvey& Inspector() const {return bHasPreview && Proposed.bReady ? Proposed : Survey;}
    bool IsBroken(int32 Id) const;
    void Track(const FString& Kind);
};
}
