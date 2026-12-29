#include "SpanMode.h"
#include "SpanWalkway.h"
#include "RidgeSession.h"
#include "RidgeArt.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"

ASpanMode::ASpanMode()
{
    DefaultPawnClass=nullptr;
    HUDClass=ASpanHUD::StaticClass();
    PrimaryActorTick.bCanEverTick=true;
    Latch=CreateDefaultSubobject<UTwinLatchComponent>(TEXT("TwinLatch"));
    Bridge=CreateDefaultSubobject<USpanStressComponent>(TEXT("SpanStress"));
    Preview=CreateDefaultSubobject<USpanStressComponent>(TEXT("Survey"));
}

void ASpanMode::StartPlay()
{
    Super::StartPlay();
    FParse::Value(FCommandLine::Get(),TEXT("SpanRun="),Run);
    FParse::Value(FCommandLine::Get(),TEXT("SpanOut="),Out);
    if (!Run.IsEmpty())
    {
        if (Out.IsEmpty()) Out=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("SpanReports")/Run);
        IFileManager::Get().MakeDirectory(*Out,true);
    }
    if (Run==TEXT("Test") || Run==TEXT("Bench") || Run==TEXT("WalkTest")) return;
    Session=MakeShared<Ridge::FSession>(*this);
    Session->Init();
}

void ASpanMode::Finish(bool bOK)
{
    if (bOK) { UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_PASS %s"),*Run); }
    else { UE_LOG(LogTemp,Error,TEXT("CLOUDSPAN_FAIL %s"),*Run); }
    FPlatformMisc::RequestExitWithStatus(false,bOK?0:1);
}

void ASpanMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    ++Frame;
    if (Run==TEXT("WalkTest")){WalkTest();return;}
    if (Frame==4 && Run==TEXT("Test")) Finish(Ridge::RunSuite(*this));
    if (Frame==4 && Run==TEXT("Bench")) Finish(Ridge::RunBench(*this));
    if (Session && Session->bReady) Session->Tick(DeltaSeconds);
}

void ASpanHUD::DrawHUD()
{
    Super::DrawHUD();
    ASpanMode* Mode=GetWorld()->GetAuthGameMode<ASpanMode>();
    if (Mode && Mode->Session && Mode->Session->bReady && Canvas) Mode->Session->RenderHUD(Canvas);
}

namespace Ridge
{
static const FString Slot=TEXT("CloudSpan_01");
void FSession::Init()
{
    PC=H.GetWorld()->GetFirstPlayerController();
    if (!PC) {H.Finish(false);return;}
    // Possession changes actor order. Always read the current input after the player controller.
    H.AddTickPrerequisiteActor(PC);
    bCapture=!H.Run.IsEmpty();
    bUseSave=!bCapture && !FParse::Param(FCommandLine::Get(),TEXT("SpanFresh"));
    PC->bShowMouseCursor=!bCapture;
    PC->bAutoManageActiveCameraTarget=false;
    FInputModeGameAndUI Mode;
    Mode.SetHideCursorDuringCapture(false);
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PC->SetInputMode(Mode);
    H.Camera=H.GetWorld()->SpawnActor<ACameraActor>();
    H.Camera->GetCameraComponent()->bConstrainAspectRatio=false;
    H.Camera->GetCameraComponent()->SetFieldOfView(45.f);
    PC->SetViewTarget(H.Camera);
    auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/CloudSpan/M_Gouache.M_Gouache"));
    if (!Mat){UE_LOG(LogTemp,Error,TEXT("CLOUDSPAN_MISSING_MATERIAL Run Tools/Lab.ps1 -Mode Material"));H.Finish(false);return;}
    const bool SunEnabled=!FParse::Param(FCommandLine::Get(),TEXT("SpanFlat")) &&
        H.GetWorld()->GetFeatureLevel()>=ERHIFeatureLevel::SM5;
    auto* Lit=SunEnabled?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/CloudSpan/M_GouacheSun.M_GouacheSun")):nullptr;
    if (Lit)
    {
        AActor* Light=H.GetWorld()->SpawnActor<AActor>();
        auto* Sun=NewObject<UDirectionalLightComponent>(Light);
        Light->SetRootComponent(Sun);
        Sun->SetMobility(EComponentMobility::Movable);
        Sun->SetWorldRotation(FRotator(-48.f,-35.f,0.f));
        Sun->SetIntensity(3.19f);
        Sun->SetCastShadows(true);
        Sun->SetShadowBias(.36f);
        Sun->SetDynamicShadowCascades(4);
        Sun->SetDynamicShadowDistanceMovableLight(13200.f);
        Sun->SetLightSourceAngle(1.3f);
        Sun->RegisterComponent();
    }
    auto Mesh=[&](bool Sunlit)
    {
        AActor* A=H.GetWorld()->SpawnActor<AActor>();
        auto* P0=NewObject<UProceduralMeshComponent>(A);
        A->SetRootComponent(P0);
        P0->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        P0->SetCanEverAffectNavigation(false);
        P0->SetCastShadow(Sunlit && Lit);
        P0->SetMaterial(0,Sunlit && Lit ? Lit : Mat);
        P0->RegisterComponent();
        return P0;
    };
    H.Backdrop=Mesh(false);
    H.Scenery=Mesh(true);
    H.Structure=Mesh(true);
    H.Moving=Mesh(true);
    if (bUseSave && UGameplayStatics::DoesSaveGameExist(Slot,0))
        H.Progress=Cast<UCloudSpanSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
    if (!H.Progress || H.Progress->Version!=1)
        H.Progress=CastChecked<UCloudSpanSave>(UGameplayStatics::CreateSaveGameObject(UCloudSpanSave::StaticClass()));
    H.Progress->Plans.SetNum(Stages);
    H.Progress->Best.SetNum(Stages);
    for (const TCHAR* Sound : {TEXT("S_Snap"),TEXT("S_Set"),TEXT("S_Crack"),TEXT("S_Bell"),TEXT("S_Pass")})
    {
        const FString Path=FString::Printf(TEXT("/Game/CloudSpan/%s.%s"),Sound,Sound);
        H.Sounds.Add(LoadObject<USoundBase>(nullptr,*Path));
    }
    Ambience();
    int32 Level=FMath::Clamp(H.Progress->Level,0,Stages-1);
    int32 Number=1;
    if (FParse::Value(FCommandLine::Get(),TEXT("SpanLevel="),Number)) Level=FMath::Clamp(Number-1,0,Stages-1);
    bReady=true;
    Select(Level);
    Camera(0.);
    Render();
    if ((H.Run.StartsWith(TEXT("Trail")) || FParse::Param(FCommandLine::Get(),TEXT("SpanTrail"))) && !BeginTrail(true))
    {
        if (bCapture) {H.Finish(false);return;}
        Notify(TEXT("无法载入栈桥示例，请检查工程资源"));
    }
    UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_READY stage=%d sounds=%d"),Level+1,H.Sounds.Num());
}
void FSession::Cue(int32 Index,float Volume,float Pitch)
{
    if (H.Run==TEXT("Movie") || H.Run==TEXT("TrailMovie")) Track(FString::Printf(TEXT("cue,%d,%.3f,%.3f"),Index,double(Volume),double(Pitch)));
    if (!bCapture && !H.Progress->bMuted && H.Sounds.IsValidIndex(Index) && H.Sounds[Index])
        UGameplayStatics::PlaySound2D(&H,H.Sounds[Index],Volume,Pitch);
}
void FSession::Ambience()
{
    if (bCapture || !H.Sounds.IsValidIndex(4) || !H.Sounds[4]) return;
    if (H.Breeze){H.Breeze->Stop();H.Breeze=nullptr;}
    if (!H.Progress->bMuted) H.Breeze=UGameplayStatics::SpawnSound2D(&H,H.Sounds[4],.072f,1.f);
}
static FString PackPlan(const FPlan& Plan)
{
    FString Data=TEXT("1");
    for (const FPiece& P0 : Plan) Data+=FString::Printf(TEXT(" %d"),P0.Tool*10000+P0.Id());
    return Data;
}
static bool Unpack(const FString& Data,const FRoute& Map,FPlan& Plan)
{
    if (Data.IsEmpty() || Data.Len()>1100) return false;
    TArray<FString> Tokens;
    Data.ParseIntoArrayWS(Tokens);
    if (Tokens.IsEmpty() || Tokens[0]!=TEXT("1") || Tokens.Num()>96) return false;
    TSet<int32> Known;
    for (int32 I=1;I<Tokens.Num();++I)
    {
        if (Tokens[I].Len()>5) return false;
        for (TCHAR Ch:Tokens[I]) if (Ch<'0' || Ch>'9') return false;
        const int32 K=FCString::Atoi(*Tokens[I]);
        const FPiece B((K/100)%100,K%100,K/10000);
        if (!Map.Allows(B) || Known.Contains(B.Id())) return false;
        Plan.Add(B);Known.Add(B.Id());
    }
    return Map.Cost(Plan)<=Map.Budget;
}
void FSession::CheckSave()
{
    // Test the actual UE save-game serializer without touching the player's slot.
    TArray<uint8> Bytes;
    UCloudSpanSave* State=CastChecked<UCloudSpanSave>(UGameplayStatics::CreateSaveGameObject(UCloudSpanSave::StaticClass()));
    State->Level=3; State->bMuted=true;
    for (int32 I=0;I<Stages;++I)
    {
        FRoute R; R.Init(I);
        State->Plans.Add(PackPlan(R.Solution));
        State->Best.Add(R.Cost(R.Solution));
    }
    Check(UGameplayStatics::SaveGameToMemory(State,Bytes),TEXT("UE serialize save"));
    const UCloudSpanSave* Read=Cast<UCloudSpanSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    Check(Read && Read->Level==3 && Read->Version==1 && Read->bMuted && Read->Plans.Num()==Stages && Read->Best==State->Best,TEXT("UE deserialize scores and options"));
    if (Read && Read->Plans.Num()==Stages) for (int32 I=0;I<Stages;++I)
    {
        FRoute R; R.Init(I);
        FPlan Plan;
        Check(Unpack(Read->Plans[I],R,Plan) && Plan==R.Solution,TEXT("saved plan round trip"));
    }
    for (const TCHAR* Bad : {TEXT(""),TEXT("2 10001"),TEXT("1 10001 10001"),TEXT("1 19999"),TEXT("1 10001.2"),TEXT("1 20001 20102 20203 20304")})
    {
        FPlan Scratch;
        Check(!Unpack(Bad,Map,Scratch),TEXT("reject malformed or unaffordable save"));
    }
}
void FSession::Persist()
{
    if (!bUseSave) return;
    H.Progress->Plans[Map.Level]=PackPlan(Pieces);
    H.Progress->Level=Map.Level;
    if (!UGameplayStatics::SaveGameToSlot(H.Progress,Slot,0)) Notify(TEXT("无法写入存档，当前方案仍可游玩"));
}
void FSession::Select(int32 Level)
{
    Map.Init(Level);
    FPlan Loaded;
    if (bUseSave && Unpack(H.Progress->Plans[Level],Map,Loaded) &&
        H.Latch->Restore(Map.Sockets,Map.Links(Loaded))) Pieces=MoveTemp(Loaded);
    else Pieces=Map.Initial;
    Undo.Reset();Redo.Reset();
    Tool=Level==0?Brace:Deck;
    Azimuth=8.;Elevation=8.;Zoom=1.;Follow=0.;bFollow=false;bGuide=false;
    bHelp=bQuit=false;ToastUntil=0;Flash=0;PlayRate=1.;
    FArt Art(Map.Level),Sky(Map.Level);
    Landscape(Art,Sky,Map);
    Sky.Submit(H.Backdrop);
    Art.Submit(H.Scenery);
    Refresh();
    UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_MAP stage=%d backgroundTriangles=%d"),Map.Level+1,(Art.Indices.Num()+Sky.Indices.Num())/3);
}
void FSession::Tick(double Dt)
{
    if (bCapture) Dt=H.Run==TEXT("Movie")?1./30.:1./60.;
    Now+=Dt;
    if (Trial.bOn && H.Run!=TEXT("InputTest")){TrailTick(Dt);return;}
    if (bCapture)
    {
        Auto(Dt);
        if (Trial.bOn) return;
    }
    else
    {
        Input(Dt);
        if (Trial.bOn) return; // F2 was consumed by the builder on this frame.
        if (!bPaused && !bHelp && !bQuit) Advance(FMath::Min(Dt,.25)*PlayRate);
    }
    Camera(Dt);
    Render();
}
void FSession::Camera(double Dt)
{
    const double Change=1.-FMath::Exp(-Dt*5.);
    const double Desired=bFollow?1.:0.;
    Follow=Dt<=0.? Desired:FMath::Lerp(Follow,Desired,Change);
    const double Width=(2.*Map.Half()+2180.)*Zoom;
    const double Yaw=-90.+Azimuth-12.*Follow;
    const FRotator Look(-Elevation-2.*Follow,Yaw,0.);
    const double Dist=FMath::Lerp(Width*1.20710678,1530.*Zoom,Follow);
    V Origin=FMath::Lerp(V(0,0,-(Map.Level==0?96.:142.)),V(TruckX()+95,0,76),Follow);
    H.Camera->SetActorLocationAndRotation(Origin-Look.Vector()*Dist,Look);
}
P FSession::Project(V Pt) const
{
    P S;
    return PC->ProjectWorldLocationToScreen(Pt,S,true)?S:P(-5000,-5000);
}
V FSession::Marker(int32 Id) const
{
    return Map.Pos(Id)+Y(Id>=Row?149:176);
}
V FSession::Deformed(int32 Id) const
{
    const int32 I=Map.Index(Id);
    V D=V::ZeroVector;
    if ((Phase==EFlow::Drive || Phase==EFlow::Delivered || Phase==EFlow::Crash) && Live.Joints.IsValidIndex(I))
        D=Live.Joints[I].OffsetCm.GetClampedToMaxSize(85.);
    return Map.Pos(Id)+D;
}
V FSession::CarPos(double X0) const
{
    const double U=(X0+Map.Half())/Bay;
    if (U<=0 || U>=Map.N) return V(X0,0,2.);
    const int32 I=FMath::FloorToInt(U);
    const double T=U-I;
    const double Ramp=Smooth(FMath::Min(U,Map.N-U)*4.);
    return FMath::Lerp(Deformed(I),Deformed(I+1),T)+Z(2.+19.*Ramp);
}
bool FSession::IsBroken(int32 Id) const
{
    return Falls.Breaks.ContainsByPredicate([&](const FSpanBreak& E){return E.Id==Id;});
}
double FSession::At(int32 Id) const
{
    if (Phase==EFlow::Build) return Inspector().MaxById.FindRef(Id);
    for (const auto& S:Live.Members) if (S.Id==Id) return S.Ratio;
    return 0.;
}
void FSession::Rebuild()
{
    FArt A(Map.Level);
    const bool Failed=Phase==EFlow::Crash;
    for (const auto& Part:Pieces)
    {
        if (IsBroken(Part.Id())) continue;
        const bool Marked=Target==Part.Id() && Phase==EFlow::Build;
        const bool Removed=Cut.Breaks.ContainsByPredicate([&](const FSpanBreak& B){return B.Id==Part.Id();});
        const bool Replaced=bHasPreview && bReplace && Part.Id()==NewPiece.Id();
        if (Replaced) continue;
        C Ink=Heat(At(Part.Id()));
        if (Marked || Removed) Ink=Hue(0xFA513D);
        if (Phase==EFlow::Build && Survey.Rest.DetachedIds.Contains(Part.Id())) Ink=Hue(0xDB7759);
        const bool Show=Marked || Removed || bHeat || Failed || (Phase==EFlow::Drive && At(Part.Id())>.90);
        MemberArt(A,Deformed(Part.A),Deformed(Part.B),Part.Tool,Ink,Show);
    }
    if (bHasPreview && Tool!=Eraser)
    {
        const C Paint=bOver?Hue(0xE44439):Hue(0x64EDC0);
        MemberArt(A,Map.Pos(NewPiece.A),Map.Pos(NewPiece.B),NewPiece.Tool,Paint,true,true);
    }
    for (const auto& J : Map.Joints)
    {
        const bool Linked=Pieces.ContainsByPredicate([&](const FPiece& B){return !IsBroken(B.Id()) && (B.A==J.Id || B.B==J.Id);});
        if (J.bFixed || Linked) Bolts(A,Deformed(J.Id),J.bFixed,J.Id<Row);
    }
    A.Submit(H.Structure);
    bDirty=false;
}
void FSession::Render()
{
    if (bDirty) Rebuild();
    FArt A(Map.Level);
    Weather(A,Map,Now);
    const double PosX=TruckX();
    const V Front=CarPos(PosX+Axle),Back=CarPos(PosX-Axle);
    V Origin=(Front+Back)*.5;
    double Pitch=FMath::RadiansToDegrees(FMath::Atan2(Front.Z-Back.Z,Axle*2.));
    double Roll=0,Yaw=0;
    const bool Driving=Phase==EFlow::Drive;
    if (Phase==EFlow::Crash)
    {
        if (bVanFalls)
        {
            const double T=FMath::Max(0.,Age-.12);
            Origin+=V(151.*T,18.*T,-490.*T*T);
            Pitch-=FMath::Min(110.,64.*T);
            Roll+=17*T;
        }
        else Pitch-=4.5*FMath::Sin(Age*16.)*FMath::Exp(-Age*3.);
        for (const FSpanBreak& B:Falls.Breaks)
        {
            const int32 Idx=FRoute::Find(Pieces,B.Id);
            if (Idx<0) continue;
            const FPiece& Part=Pieces[Idx];
            const V U=Map.Pos(Part.A),W=Map.Pos(Part.B);
            const double T=FMath::Max(0.,Age-.10*B.Wave);
            const double Sign=(B.Id%2==0)?1.:-1.;
            const V Centre=(U+W)*.5+V(45*Sign*T,18.*(B.Id%5-2)*T,-490*T*T);
            const FQuat R=FRotator(Sign*(51+B.Id%50)*T,17*T,Sign*42*T).Quaternion();
            const V End=R.RotateVector((W-U)*.5);
            if (Centre.Z>-1550) MemberArt(A,Centre-End,Centre+End,Part.Tool,Hue(0xC55034),true);
            if (T<1.5)
            {
                const V Pivot=FMath::Lerp(U,W,B.Alpha);
                for (int I=0;I<16;++I)
                {
                    const V Velocity=Ring(I*2.399+Sign,105+I*13)+Z(130.+(I*143)%290);
                    A.Gem(Pivot+Velocity*T-Z(490.*T*T),V(6.,4.,10.)*(1.-.6*T),
                        I%2?Hue(0xF6A542):Hue(0x804832),4,I*T);
                }
            }
        }
    }
    if (Origin.Z>-1490)
    {
        if (!bVanFalls)
        {
            const C Umbra=Hue(0x625141);
            if (FMath::Abs(PosX)>Map.Half()+176)
                A.Disc(V(PosX+10,0,3.1),193,102,Umbra);
            else
            {
                for (int I=-9;I<=9;++I)
                {
                    const double DX=I*18., W=99.*FMath::Sqrt(1.-FMath::Square(DX/180.));
                    V C0=CarPos(PosX+DX-9),C1=CarPos(PosX+DX+9);
                    C0.Z+=2;C1.Z+=2;
                    A.Quad(C0-Y(W),C0+Y(W),C1+Y(W),C1-Y(W),Umbra);
                }
            }
        }
        if (Driving) Origin.Z+=.55+.55*FMath::Sin(Travel*.21);
        Van(A,Origin,Pitch,Roll,Yaw,Travel,Now,Map.Level==3);
    }
    if (Phase==EFlow::Delivered && Age<2.7)
    {
        for (int I=0;I<120;++I)
        {
            const double T=FMath::Max(0.,Age-(I%17)*.019);
            if (T<=0.) continue;
            const V Start0=V(Map.Half()+241,-167,210);
            const V Pos=Start0+T*(Ring(I*2.401,61+(I*751)%340)+Z(335+(I*89)%610))-Z(490*T*T);
            if (Pos.Z>4)
                A.Face(Pos,Ring(I*T,9),Z(8.*FMath::Sin(I+4.*T)),I%2?Hue(0xFFAB28):Hue(0x47C9AD));
        }
    }
    A.Submit(H.Moving);
}
} // namespace Ridge
