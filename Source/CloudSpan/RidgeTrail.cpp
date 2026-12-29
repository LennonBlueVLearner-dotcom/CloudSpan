#include "RidgeSession.h"
#include "RidgeArt.h"
#include "SpanWalkway.h"

#include "Camera/CameraActor.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace Ridge
{
namespace
{
constexpr double Height=2.,Mass=100.,RunSpeed=505.,Launch=410.,GoalX=976.;
static const V SpawnPoint(-998,0,112);

// A small, original articulated mountain-post robot. The capsule provides real ground/jump motion.
// The two links of each leg meet at a knee derived from the hip, ankle and preferred bend direction.
void Courier(FArt& A,V Feet,double Face,double Gait,double Weight,bool Air,double Fall,double Time,bool Won)
{
    const C Yellow=Hue(0xFCB327),Gold=Hue(0xE37419),Steel=Hue(0x154355),Dark=Hue(0x102533);
    const C Teal=Hue(0x16867B),Paper=Hue(0xFFF2CF),Mint=Hue(0x85FFF3),Coral=Hue(0xDF4E2A);
    const double Bob=FMath::Sin(Gait*2.)*2.*Weight+FMath::Sin(Time*3.5)*.7;
    const V I=Ring(Face),J=Z(1)^I,K=Z(1);
    auto L=[&](double P0,double H,double W){return Feet+I*P0+J*H+K*(W+Bob);};
    auto Box=[&](V O,double D,double W,double H,C Paint){A.Prism(O,I*(D*.5),J*(W*.5),K*(H*.5),Paint);};
    A.Rod(L(0,0,70),L(0,0,86),18,23,Steel,10);
    A.Rod(L(0,0,82),L(0,0,119),22,26,Yellow,10);
    A.Rod(L(0,0,81),L(0,0,87),23,24,Teal,10);
    A.Rod(L(0,0,116),L(0,0,126),26,24,Coral,12);
    A.Rod(L(0,0,124),L(0,0,130),15,15,Steel,10);
    // Mail pack, envelope on the flap and reflective bands.
    Box(L(-26,0,97),23,44,53,Steel);
    Box(L(-30,0,98),21,46,45,Teal);
    Box(L(-31,0,113),23,48,12,Yellow);
    Box(L(-42,0,97),3,30,18,Paper);
    for (double Sign:{-1.,1.})
    {
        A.Beam(L(-44,Sign*14,105),L(-44,0,97),2.1,2.1,Coral);
        Box(L(-32,Sign*23,94),17,3,6,Paper);
        const double T=Gait+(Sign>0.?0.:Circle*.5);
        const double Pace=FMath::Sin(T)*Weight;
        const V Hip=L(0,Sign*13,75);
        const double U=Air?Sign*20.:Pace*32.;
        const double Lift=Air?(Sign>0.?21.:8.):FMath::Max(0.,FMath::Cos(T))*18.*Weight;
        const V Ankle=Feet+I*U+J*(Sign*14.)+K*(13.+Lift);
        const V Axis0=(Ankle-Hip).GetSafeNormal();
        const V Bend=V::VectorPlaneProject(I,Axis0).GetSafeNormal();
        const double Half=V::Distance(Hip,Ankle)*.5;
        const V Knee=(Hip+Ankle)*.5+Bend*FMath::Sqrt(FMath::Max(0.,FMath::Square(Air?37.:FMath::Lerp(32.2,37.,Weight))-Half*Half));
        A.Rod(Hip,Knee,9.,8.,Steel,7);
        A.Gem(Knee,V(10,10,10),Dark,8);
        A.Rod(Knee,Ankle,8.,6.8,Teal,8);
        A.Rod(Ankle+K*5,Ankle+K*10,8.,Yellow,8);
        Box(Ankle+I*4.-Z(4),30,18,14,Steel);
        Box(Ankle+I*5.-Z(10),32,19,5,Dark);
        Box(Ankle+I*15.-Z(2),10,18,9,Gold);
        const V Shoulder=L(0,Sign*27,111);
        const double Swing=Air?Sign*.85:-Pace;
        const double Wave=Won && Sign>0.?1.:0.;
        const V Elbow=Shoulder+I*(Swing*17.-5.)+J*(Sign*(6.+Fall*9.))+K*(-23.+FMath::Abs(Swing)*7.+Wave*39.);
        const V Hand=Elbow+I*(14.+Swing*10.)+J*(Sign*(2.+Wave*10.*FMath::Sin(Time*10)))+
            K*(-17.+FMath::Abs(Swing)*15.+(Air?16.:0.)+Wave*39.);
        A.Gem(Shoulder,V(12,12,12),Gold,9);
        A.Rod(Shoulder,Elbow,8.,7.,Yellow,8);
        A.Gem(Elbow,V(8,8,8),Dark,8);
        A.Rod(Elbow,Hand,7.,9.,Teal,8);
        A.Gem(Hand,V(10,10,10),Steel,9);
    }
    // Helmet with visor and illuminated eyes, turned slightly towards the camera.
    V Look=Ring(Face+(I.X>0.?.57:-.57));
    V Ear=K^Look;
    const V Head=L(3,0,145.);
    A.Rod(Head-Z(16),Head+Z(9),25.,29.,Paper,12);
    A.Rod(Head+Z(9),Head+Z(20),30.,22.,Yellow,12);
    A.Rod(Head+Z(20),Head+Z(23),22.,11.,Gold,12);
    A.Prism(Head+Look*22.,Look*6.5,Ear*19.,Z(11.5),Dark);
    A.Prism(Head+Look*24.+Z(11),Look*10.,Ear*21.,Z(2.8),Gold);
    for (double S:{-1.,1.})
    {
        const V Eye=Head+Look*29+Ear*(S*9);
        A.Prism(Eye,Look*1.7,Ear*2.6,Z(FMath::Frac(Time*.25)>.97?1.:5.),Mint);
        A.Rod(Head+Ear*(S*24),Head+Ear*(S*31),10.,Steel,9);
        A.Rod(Head+Ear*(S*31),Head+Ear*(S*33),7.,Yellow,9);
    }
    A.Rod(Head-Look*13.+Z(19),Head-Look*18.+Z(36),1.9,Dark,6);
    A.Gem(Head-Look*18.+Z(36),V(5.2),Coral,7);
}
}

bool FSession::BeginTrail(bool Frail)
{
    if (Trial.bOn) return ResetTrail(Frail);
    H.StrongBridge=LoadClass<ASpanWalkway>(nullptr,TEXT("/Game/CloudSpanExamples/BP_PostBridge.BP_PostBridge_C"));
    H.WeakBridge=LoadClass<ASpanWalkway>(nullptr,TEXT("/Game/CloudSpanExamples/BP_FrailBridge.BP_FrailBridge_C"));
    if (!H.StrongBridge || !H.WeakBridge)
    {
        Notify(TEXT("缺少栈桥蓝图，请检查示例资源"));
        return false;
    }
    if (Phase!=EFlow::Build) Refresh();
    Clear();bQuit=bHelp=bFollow=bHide=false;Follow=0;
    Trial=FTrail(); Trial.bOn=true;
    Trial.Route.Init(0);
    AActor* Land=H.GetWorld()->SpawnActor<AActor>();
    if (!Land){EndTrail();return false;}
    Trial.Landing=Land;
    USceneComponent* Root=NewObject<USceneComponent>(Land);
    Land->SetRootComponent(Root);Root->RegisterComponent();
    auto Solid=[&](V Point,V Half)
    {
        UBoxComponent* Box=NewObject<UBoxComponent>(Land);
        Box->SetupAttachment(Root);
        Box->SetRelativeLocation(Point);
        Box->InitBoxExtent(Half);
        Box->SetCanEverAffectNavigation(false);
        Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Box->RegisterComponent();
    };
    for (double S:{-1.,1.})
    {
        Solid(V(S*1275,0,Height-45),V(475,175,45));
        Solid(V(S*1460,0,Height+150),V(12,193,240));
        for (double Side:{-1.,1.}) Solid(V(S*1250,Side*180,Height+40),V(449,10,47));
    }
    H.Walker=H.GetWorld()->SpawnActor<ACharacter>(SpawnPoint,FRotator::ZeroRotator);
    if (!H.Walker){EndTrail();return false;}
    PC->Possess(H.Walker);
    H.Walker->bUseControllerRotationYaw=false;
    UCharacterMovementComponent* Move=H.Walker->GetCharacterMovement();
    Move->MaxWalkSpeed=RunSpeed; Move->JumpZVelocity=Launch; Move->Mass=Mass;
    Move->AirControl=.75f;Move->MaxAcceleration=5200.f;Move->BrakingDecelerationWalking=3600.f;
    PC->SetViewTarget(H.Camera);
    PC->bShowMouseCursor=false;
    FArt Background(0),Sky(0);
    Landscape(Background,Sky,Trial.Route);
    Sky.Submit(H.Backdrop);Background.Submit(H.Scenery);
    H.Structure->ClearAllMeshSections();
    if (!ResetTrail(Frail)){EndTrail();return false;}
    // Update the view immediately. Handle gameplay keys only on the next input frame.
    Trial.Trace=TEXT("frame,run,x_cm,feet_z_cm,ground,bridge_contact,ratio,broken,jumps,won,lost\n");
    TrailTick(0.);
    return true;
}

bool FSession::ResetTrail(bool Frail)
{
    if (!H.Walker) return false;
    H.Walker->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    if (H.Walkway) H.Walkway->Destroy();
    UClass* Type=Frail?H.WeakBridge.Get():H.StrongBridge.Get();
    H.Walkway=H.GetWorld()->SpawnActor<ASpanWalkway>(Type,V(-800,0,Height),FRotator::ZeroRotator);
    if (!H.Walkway) return false;
    if (Frail)
    {
        // The playable variant leaves a safe central landing. Both red intervals are solved, never hardcoded.
        H.Walkway->DeckSection.BendingKNm=14.80;
        if (!H.Walkway->RebuildWalkway()) return false;
    }
    if (!H.Walkway->bReady || !H.Walkway->LastReport.bSafe) return false;
    Trial.bFrail=Frail;Trial.bWon=Trial.bLost=Trial.bWasAirborne=false;
    Trial.Clock=Trial.Gait=Trial.Weight=Trial.Age=Trial.JumpWindow=0.;
    Trial.Face=.24;Trial.Focus=SpawnPoint.X;Trial.Peak=0.;Trial.JumpCount=0;
    Trial.Danger.Reset();
    bool Open=false;
    for (int32 I=-800;I<=800;I+=5)
    {
        const FSpanReport R=H.Walkway->PreviewCargo(V(I,0,Height),Mass);
        if (!R.bValid) return false;
        if (!R.bSafe)
        {
            if (!Open) Trial.Danger.Add(P(I,I));
            Trial.Danger.Last().Y=I;
        }
        Open=!R.bSafe;
    }
    H.Walker->SetActorLocation(SpawnPoint,false,nullptr,ETeleportType::TeleportPhysics);
    H.Walker->GetCharacterMovement()->StopMovementImmediately();
    H.Walker->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_TRAIL type=%d zones=%d"),int(Frail),Trial.Danger.Num());
    for (P Band:Trial.Danger) UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_ZONE %.0f %.0f"),Band.X,Band.Y);
    return true;
}
void FSession::EndTrail()
{
    if (H.Walker){PC->UnPossess();H.Walker->Destroy();H.Walker=nullptr;}
    if (H.Walkway){H.Walkway->Destroy();H.Walkway=nullptr;}
    if (Trial.Landing.IsValid()) Trial.Landing->Destroy();
    Trial=FTrail();
    PC->bShowMouseCursor=!bCapture;
    PC->SetViewTarget(H.Camera);
    FArt Background(Map.Level),Sky(Map.Level);
    Landscape(Background,Sky,Map);
    Sky.Submit(H.Backdrop);Background.Submit(H.Scenery);
    Buttons.Reset();OnButton=EButton::None;Clear();ToastUntil=0.;
    Camera(0.); Render();
}

void FSession::TrailTick(double Dt)
{
    auto& S=Trial;
    const int32 F=H.Frame;
    auto* Man=H.Walker.Get();
    auto* Move=Man->GetCharacterMovement();
    auto Press=[&](FKey Key){return PC->WasInputKeyJustPressed(Key);};
    auto Held=[&](FKey Key){return PC->IsInputKeyDown(Key);};
    auto Restart=[&](bool Frail)
    {
        if (ResetTrail(Frail)){Cue(1,.49f,1.16f);return true;}
        bBad=true;EndTrail();Notify(TEXT("栈桥重建失败"));return false;
    };
    double Forward=0.,Side=0.;
    bool Jump=false;
    if (Dt<=0.) { /* initial view */ }
    else if (!bCapture || H.Run==TEXT("InputTest"))
    {
        if (Press(EKeys::Escape) || Press(EKeys::F2)){EndTrail();return;}
        if (Press(EKeys::F10)) S.bHidden=!S.bHidden;
        if (Press(EKeys::M)) Dispatch(EButton::Mute);
        if (Press(EKeys::C)) S.bFar=!S.bFar;
        if (Press(EKeys::G)) S.bAuto=!S.bAuto;
        if (Press(EKeys::One) && !Restart(false)) return;
        if (Press(EKeys::Two) && !Restart(true)) return;
        Jump=Press(EKeys::SpaceBar);
        if (Press(EKeys::R) || (Jump && (S.bWon || S.bLost)))
        {
            if (!Restart(S.bFrail)) return;
            Jump=false;
        }
        Forward=double(Held(EKeys::D)||Held(EKeys::Right))-double(Held(EKeys::A)||Held(EKeys::Left));
        Side=double(Held(EKeys::S)||Held(EKeys::Down))-double(Held(EKeys::W)||Held(EKeys::Up));
    }
    else
    {
        // Normal CharacterMovement drives the three runs. Only the input is scripted.
        if (F==15) Check(S.Danger.Num()==2,TEXT("two solved risk intervals"));
        if (F==170)
        {
            Check(S.bLost && H.Walkway->bBroken,TEXT("continuous run breaks deck"));
            if (!Restart(true)) {H.Finish(false);return;}
            S.bAuto=true;
        }
        if (F==486)
        {
            Check(S.bWon && S.JumpCount==2 && !H.Walkway->bBroken,TEXT("two jumps cross frail deck"));
            if (!Restart(false)) {H.Finish(false);return;}
            S.bAuto=false;
            S.bFar=true;
        }
        if (F==676) S.bFar=false;
        if ((F>=24 && F<157) || (F>=190 && F<480) || (F>=509 && F<806)) Forward=1.;
        if (F==802) Check(S.bWon && S.JumpCount==0 && S.Danger.IsEmpty(),TEXT("reinforced walk"));
    }
    S.Clock+=Dt;S.Age+=Dt;
    const V Pos=Man->GetActorLocation();
    const V Speed0=Man->GetVelocity();
    const bool Ground=Move->IsMovingOnGround();
    S.Peak=FMath::Max(S.Peak,H.Walkway->LastReport.PeakRatio);
    if (!S.bLost && !S.bWon)
    {
        if (H.Walkway->bBroken || Pos.Z< -56.)
        {
            S.bLost=true;S.Age=0.;Cue(2,.63f,.91f);
        }
        else if (Ground && Pos.X>GoalX)
        {
            S.bWon=true;S.Age=0.;Cue(3,.5f,1.07f);
        }
        else
        {
            V Intent=V(Forward,Side,0).GetSafeNormal();
            if (Pos.X< -1180. && Intent.X<0.) Intent.X=0.;
            Man->AddMovementInput(Intent,1.f);
            if (Jump) S.JumpWindow=.22;
            if (S.bAuto && Forward>0. && Ground && Speed0.X>460.)
            {
                for (const auto& Band:S.Danger)
                {
                    const double Gap=Band.X-Pos.X;
                    if (Gap>0. && Gap<=93.) S.JumpWindow=.2;
                }
            }
            if (S.JumpWindow>0. && Ground && Man->CanJump())
            {
                Man->Jump();S.JumpWindow=0.;++S.JumpCount;
                Cue(0,.26f,1.25f);
            }
            else Man->StopJumping();
            S.JumpWindow=FMath::Max(0.,S.JumpWindow-Dt);
        }
    }
    if (S.bLost && S.Age>1.45 && Move->MovementMode!=MOVE_None) Move->DisableMovement();
    if (Ground && S.bWasAirborne && S.Clock>.32 && !S.bLost) Cue(0,.22f,.73f);
    S.bWasAirborne=!Ground;
    const double Horizontal=Speed0.Size2D();
    S.Gait+=Horizontal*(Circle/179.)*Dt;
    S.Weight=FMath::Lerp(S.Weight,Sat(Horizontal/RunSpeed),1.-FMath::Exp(-Dt*18.));
    if (Horizontal>12.)
    {
        const double Wanted=FMath::Atan2(Speed0.Y,Speed0.X);
        S.Face+=FMath::UnwindRadians(Wanted-S.Face)*(1.-FMath::Exp(-Dt*17.));
    }
    if (S.bWon) S.Face=FMath::Lerp(S.Face,1.36,1.-FMath::Exp(-Dt*5.));
    S.Focus=FMath::Lerp(S.Focus,FMath::Clamp(Pos.X,-1110.,1030.),1.-FMath::Exp(-Dt*10.));
    S.View=FMath::Lerp(S.View,S.bFar?1.:0.,1.-FMath::Exp(-Dt*6.));
    const FRotator Look(-17.+8.*S.View,-74.-11.*S.View,0.);
    const V Focus=FMath::Lerp(V(S.Focus+150.,0,66.+FMath::Clamp((Pos.Z-96.)*.22,-125.,26.)),V(0,0,-92.),S.View);
    H.Camera->SetActorLocationAndRotation(Focus-Look.Vector()*FMath::Lerp(1530.,3740.,S.View),Look);
    DrawTrail();

    if (!bCapture || Dt<=0. || H.Run==TEXT("InputTest")) return;
    if (H.Run==TEXT("TrailTest"))
    {
        const auto* WalkedBridge=H.Walkway.Get();
        S.Trace+=FString::Printf(TEXT("%d,%s,%.3f,%.3f,%d,%d,%.9f,%d,%d,%d,%d\n"),F,
            !S.bFrail?TEXT("braced"):S.bAuto?TEXT("assist"):TEXT("run"),Pos.X,Pos.Z-Man->GetSimpleCollisionHalfHeight(),
            int(Ground),WalkedBridge->GroundedCharacters,WalkedBridge->LastReport.PeakRatio,int(WalkedBridge->bBroken),S.JumpCount,int(S.bWon),int(S.bLost));
        if (F==22) Capture(TEXT("17-Start"));
        if (F==82) Capture(TEXT("18-Approach"));
        if (F==130) Capture(TEXT("19-Break"));
        if (F==287) Capture(TEXT("20-Leap"));
        if (F==466) Capture(TEXT("21-Arrival"));
        if (F==635) Capture(TEXT("22-Steady"));
        if (F==698) Capture(TEXT("23-Deck"));
    }
    if (H.Run==TEXT("TrailMovie") && F>=12 && F<852 && F%2==0)
        Capture(FString::Printf(TEXT("Frame%04d"),(F-12)/2));
    if (F==856)
    {
        if (H.Run==TEXT("TrailTest"))
            Check(FFileHelper::SaveStringToFile(S.Trace,*(H.Out/TEXT("Trail.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM),TEXT("record bridge contact"));
        const auto SavedPlan=Pieces;
        EndTrail();
        Check(!Trial.bOn && !H.Walkway && !H.Walker && SavedPlan==Pieces,TEXT("return to builder"));
    }
}

void FSession::DrawTrail()
{
    const auto& S=Trial;
    FArt A(0);
    Weather(A,S.Route,Now);
    A.Disc(V(-1370,0,3.4),190.,95.,Hue(0x70563C));
    Van(A,V(-1370,0,3.),0.,0.,0.,0.,Now,false);
    const bool Down=H.Walkway->bBroken;
    const C Blue=Hue(0x113947),Mint=Hue(0x4FE7B1),Warning=Hue(0xF7552D),Sun=Hue(0xFFB832);
    if (!Down)
    {
        for (const auto& Band:S.Danger)
        {
            const double X0=Band.X,X1=Band.Y;
            // Deck paint is a visualization of the solved 100 kg footprint, not a gameplay trigger.
            for (double Side:{-1.,1.})
            {
                A.Box(V(.5*(X0+X1),Side*113,3.6),V(X1-X0,30,2.4),Warning);
                for (double I=X0+10.;I<X1-12.;I+=32.)
                    A.Beam(V(I,Side*124,5.1),V(I+11,Side*102,5.1),10.,1.4,Blue);
                A.Box(V(.5*(X0+X1),Side*141,-11),V(X1-X0,4,24),Warning);
                for (double U=X0+6;U<X1-16;U+=32.)
                    A.Beam(V(U,Side*144,-21),V(U+12,Side*144,-1),3.,11.,Blue,Y(1.));
            }
            for (double I : {X0,X1}) A.Box(V(I,0,3.5),V(5.,207,2.),Warning);
            // Mark a take-off window, letting the player land on the small safe area at midspan.
            const double Tip=X0-89.;
            for (double I:{Tip-21.,Tip+8.})
                for (double Side:{-1.,1.})
                    A.Beam(V(I,Side*54,5.),V(I+20.,0,5.),15.,2.7,Mint);
            A.Box(V(Tip,142,-12),V(83,4.,14.),Mint);
        }
    }
    else if (S.Age<2.3)
    {
        for (const auto& Piece:H.Walkway->LastFailure.Breaks)
        {
            if (Piece.Id>=4) continue;
            const double T=FMath::Max(0.,S.Age-.045*Piece.Wave);
            const double Sign=Piece.Id%2?1.:-1.;
            for (int32 J=0;J<6;++J)
            {
                const V Centre(-800.+400*Piece.Id+(J+.5)*400./6.+(J-2)*25*T,Sign*(12+10*J)*T,
                    -15.+(J%3)*22.*T-490.*T*T);
                const FQuat Q=FRotator((J-2)*62.*T,32*J*T,Sign*(61+J*23)*T).Quaternion();
                A.Prism(Centre,Q.RotateVector(X(32)),Q.RotateVector(Y(139)),Q.RotateVector(Z(11)),Hue(J%2?0xBC6731:0xDF9B51));
            }
        }
    }
    const V Feet=H.Walker->GetActorLocation()-Z(H.Walker->GetSimpleCollisionHalfHeight());
    const bool Air=!H.Walker->GetCharacterMovement()->IsMovingOnGround();
    if (!Air && (!Down || FMath::Abs(Feet.X)>840.))
        A.Disc(V(Feet.X,Feet.Y,6.7),30.,18.,Hue(0x6D5034));
    if (Feet.Z>-920.)
        Courier(A,Feet,S.Face,S.Gait,S.Weight,Air,S.bLost?1.:0.,Now,S.bWon);
    // A mail flag marks the landing and folds back when the courier arrives.
    const V Pole(GoalX+46,-125,0);
    A.Rod(Pole,Pole+Z(246),4.,Blue,8);
    A.Gem(Pole+Z(249),V(8),Sun,7);
    const V Top=Pole+Z(231.);
    for (int J=0;J<12;++J)
    {
        auto Strip=[&](double U){return Top+V(U*96.,U*13.*FMath::Sin(Now*4.-U*6.),U*5.*FMath::Cos(Now*4.+U));};
        const V L0=Strip(J/12.),L1=Strip((J+1)/12.);
        A.Quad(L0,L1,L1-Z(62.),L0-Z(62.),J==0?Sun:Hue(0x198275));
    }
    const V Envelope=Top+V(47,18,-32);
    A.Face(Envelope,X(24),Z(15),Hue(0xFFF2CF));
    for (double Sign:{-1.,1.}) A.Beam(Envelope+V(Sign*24.,2.,15),Envelope+V(0,2,-3),3.,3.,Hue(0xBA4D24));
    if (S.bWon && S.Age<2.4)
    {
        for (int32 K=0;K<64;++K)
        {
            const double T=FMath::Max(0.,S.Age-.014*(K%21));
            const V Point=Pole+Z(212)+T*(Ring(2.399*K,37+K*3)+Z(206.+K*4))-Z(490.*T*T);
            if (Point.Z>5 && T>0.) A.Face(Point,Ring(K*T,6),Z(7.*FMath::Sin(K+T*4)),K%2?Mint:Sun);
        }
    }
    A.Submit(H.Moving);
}
} // namespace Ridge
