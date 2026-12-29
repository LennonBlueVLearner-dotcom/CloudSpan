#include "SpanMode.h"

#include "Algo/Reverse.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace Ridge
{
struct FCheck
{
    int32 Count=0,Failures=0;
    FString Rows=TEXT("test,pass,actual,expected,tolerance\n");
    void Near(FString Test,double Value,double Target,double Tolerance=1.e-6)
    {
        ++Count;
        const bool Ok=FMath::IsFinite(Value) && FMath::Abs(Value-Target)<=Tolerance;
        Rows+=FString::Printf(TEXT("%s,%d,%.12g,%.12g,%.5g\n"),*Test,int(Ok),Value,Target,Tolerance);
        if (!Ok)
        {
            UE_LOG(LogTemp,Error,TEXT("CLOUDSPAN_CHECK %s got %.10g expected %.10g"),*Test,Value,Target);
            ++Failures;
        }
    }
    void Yes(FString Test,bool Passed){Near(Test,Passed?1.:0.,1.,0.);}
};
static FSpanJoint Node(int32 Id,V Position,bool Root=false)
{
    FSpanJoint J;
    J.Id=Id;J.Position=Position;J.bFixed=Root;
    return J;
}
static FSpanMember Beam(int32 Id,int32 A,int32 B)
{
    FSpanMember M;
    M.Id=Id;M.A=A;M.B=B;
    M.Section.MassKgPerM=0.;
    M.Section.BendingRigidityKNm2=5000.;
    M.Section.AxialRigidityKN=200000.;
    M.Section.BendingKNm=60.;
    return M;
}
static FSpanLoad Load(int32 Id,V Force,double T=-1.)
{
    FSpanLoad L;
    L.Id=Id;L.ForceKN=Force;L.bOnMember=T>=0.;L.Alpha=T;
    return L;
}
static void LatchChecks(FCheck& T,ASpanMode& Mode)
{
    UTwinLatchComponent* L=Mode.Latch;
    FTLAnchor A,B,C;
    A.Id=10; B.Id=11; C.Id=12;
    A.Position=V(10000001,100,4768);
    B.Position=A.Position+V(300,400,0);
    C.Position=A.Position+V(0,0,500);
    FTLPart Mesh;
    Mesh.LocalA=V(-110,41,-28); Mesh.LocalB=V(290,41,-28);
    Mesh.MinScale=.5;Mesh.MaxScale=1.5;
    Mesh.RollDegrees=31.;
    T.Yes(TEXT("restore 3"),L->Restore({A,B,C},{}));
    auto Fit=L->Preview(10,11,Mesh,{});
    T.Yes(TEXT("valid fit"),Fit.IsValid());
    T.Near(TEXT("off centre A error cm"),V::Dist(A.Position,Fit.Transform.TransformPosition(Mesh.LocalA)),0.);
    T.Near(TEXT("off centre B error cm"),V::Dist(B.Position,Fit.Transform.TransformPosition(Mesh.LocalB)),0.);
    T.Near(TEXT("stretch x"),Fit.Transform.GetScale3D().X,1.25);
    const auto Pole=L->Preview(10,12,Mesh,{});
    T.Yes(TEXT("vertical"),Pole.IsValid());
    T.Near(TEXT("vertical error cm"),V::Dist(C.Position,Pole.Transform.TransformPosition(Mesh.LocalB)),0.);
    // Validate both signed principal directions and a skewed, uniformly scaled pair.
    for (int32 Axis=0;Axis<3;++Axis)
    for (int32 Sign : {-1,1})
    {
        FTLPart Param=Mesh;
        Param.LocalA=V(-18,40,361);
        Param.LocalB=Param.LocalA;
        Param.LocalB[Axis]+=Sign*400.;
        const auto Turn=L->Preview(10,11,Param,{});
        const FString Label=FString::Printf(TEXT("axis %d sign %d"),Axis,Sign);
        T.Yes(Label,Turn.IsValid());
        T.Near(Label+TEXT(" end A"),V::Dist(A.Position,Turn.Transform.TransformPosition(Param.LocalA)),0.);
        T.Near(Label+TEXT(" end B"),V::Dist(B.Position,Turn.Transform.TransformPosition(Param.LocalB)),0.);
        T.Near(Label+TEXT(" stretch"),Turn.Transform.GetScale3D()[Axis],1.25);
        T.Near(Label+TEXT(" thickness"),Turn.Transform.GetScale3D()[(Axis+1)%3],1.);
    }
    FTLPart Skew=Mesh;
    Skew.LocalB=Skew.LocalA+V(240,-320,30);
    T.Yes(TEXT("skew needs uniform mode"),!L->Preview(10,11,Skew,{}).IsValid());
    Skew.bUniformScale=true;
    const auto Oblique=L->Preview(10,12,Skew,{});
    T.Yes(TEXT("diagonal sockets"),Oblique.IsValid() && Oblique.Transform.GetScale3D().IsUniform());
    T.Near(TEXT("diagonal sockets A"),V::Dist(A.Position,Oblique.Transform.TransformPosition(Skew.LocalA)),0.);
    T.Near(TEXT("diagonal sockets B"),V::Dist(C.Position,Oblique.Transform.TransformPosition(Skew.LocalB)),0.);
    // A real UE static mesh socket pair under an already rotated and scaled component.
    UStaticMesh* SocketMesh=NewObject<UStaticMesh>();
    UStaticMeshSocket* First=NewObject<UStaticMeshSocket>(SocketMesh);
    First->SocketName=TEXT("Upper"); First->RelativeLocation=V(37,-10,340);
    UStaticMeshSocket* Second=NewObject<UStaticMeshSocket>(SocketMesh);
    Second->SocketName=TEXT("Lower"); Second->RelativeLocation=V(37,-10,-60);
    SocketMesh->AddSocket(First); SocketMesh->AddSocket(Second);
    UStaticMeshComponent* TestMesh=NewObject<UStaticMeshComponent>(&Mode);
    TestMesh->SetStaticMesh(SocketMesh);
    const FTransform Pose(FRotator(11,52,-12),V(16000,1150,220),V(1.4));
    TestMesh->SetWorldTransform(Pose);
    FTLAnchor Read;
    T.Yes(TEXT("UE read world socket"),L->ReadSocket(TestMesh,First->SocketName,5,Read));
    T.Near(TEXT("UE socket world position"),V::Dist(Read.Position,Pose.TransformPosition(First->RelativeLocation)),0.);
    FTLPart Imported;
    T.Yes(TEXT("UE read part sockets"),L->ReadPartSockets(TestMesh,First->SocketName,Second->SocketName,Mesh,Imported));
    T.Near(TEXT("UE socket local position"),V::Dist(Imported.LocalB,Second->RelativeLocation),0.);
    const auto Fitted=L->Preview(10,11,Imported,{});
    T.Yes(TEXT("UE part from vertical mesh"),Fitted.IsValid());
    T.Near(TEXT("UE fitted socket error"),V::Dist(Fitted.Transform.TransformPosition(Second->RelativeLocation),B.Position),0.);
    T.Yes(TEXT("UE missing part socket"),!L->ReadPartSockets(TestMesh,First->SocketName,TEXT("Missing"),Mesh,Imported));
    T.Yes(TEXT("UE repeated socket"),!L->ReadPartSockets(TestMesh,First->SocketName,First->SocketName,Mesh,Imported));
    Fit.Transform=FTransform(V(123,456,789)); // Ignore tampered client pose.
    const auto Actual=L->Commit(14,Fit,Mesh,{});
    T.Yes(TEXT("commit"),Actual.IsValid());
    T.Near(TEXT("recomputed pose"),V::Dist(B.Position,Actual.Transform.TransformPosition(Mesh.LocalB)),0.);
    T.Yes(TEXT("old preview"),L->Commit(16,Pole,Mesh,{}).Reason==ETLReason::Outdated);
    T.Yes(TEXT("duplicate either way"),L->Preview(11,10,Mesh,{}).Reason==ETLReason::Duplicate);
    T.Yes(TEXT("full"),L->Preview(10,12,Mesh,{}).Reason==ETLReason::Occupied);
    const auto Rev=L->GetRevision();
    T.Yes(TEXT("atomic invalid restore"),!L->Restore({A,A},{}) && L->GetRevision()==Rev && L->GetLinks().Num()==1);
    T.Yes(TEXT("release"),L->Release(14) && !L->Release(14) && L->FreeSlots(10)==1);
    Mesh.MaxScale=1.;
    T.Yes(TEXT("too long"),L->Preview(10,11,Mesh,{}).Reason==ETLReason::Length);
    Mesh.MaxScale=1.5;
    A.MinFacingCos=.9; A.Out=V(-1,0,0);
    C.Accepts=2;
    L->Restore({A,B,C},{});
    T.Yes(TEXT("outward cone"),L->Preview(10,11,Mesh,{}).Reason==ETLReason::Direction);
    T.Yes(TEXT("incompatible"),L->Preview(10,12,Mesh,{}).Reason==ETLReason::TypeMismatch);
    A.MinFacingCos=-1;
    B.bEnabled=false;
    L->Restore({A,B},{});
    T.Yes(TEXT("disabled"),L->Preview(10,11,Mesh,{}).Reason==ETLReason::Disabled);
    B.bEnabled=true;
    A.Position=V(-250,0,200);B.Position=V(250,0,200);
    L->Restore({A,B},{});
    Mesh.bCheckClearance=true;
    auto Proposed=L->Preview(10,11,Mesh,{});
    T.Yes(TEXT("empty clearance"),Proposed.IsValid());
    AActor* Wall=Mode.GetWorld()->SpawnActor<AActor>();
    auto* Box=NewObject<UBoxComponent>(Wall);
    Wall->SetRootComponent(Box);
    Box->InitBoxExtent(V(40,100,100));
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionResponseToAllChannels(ECR_Block);
    Box->SetWorldLocation(V(0,0,200));
    Box->RegisterComponent();
    T.Yes(TEXT("new blocker between preview and commit"),L->Commit(20,Proposed,Mesh,{}).Reason==ETLReason::Obstructed);
    T.Yes(TEXT("ignore preview actor"),L->Preview(10,11,Mesh,{Wall}).IsValid());
    Wall->Destroy();

    FTLScreenPoint S1,S2;
    S1.Id=8; S1.Pixel=P(100,80); S1.Depth=5;
    S2.Id=4; S2.Pixel=P(120,80); S2.Depth=6;
    FTLPickRules Rules;
    int32 Last=-1,Sticky=0,Base=0,Prev=-1;
    for (int32 I=0;I<240;++I)
    {
        const P Cursor(110+(I%2?1.5:-1.5),80);
        int32 A0=L->Pick({S1,S2},Cursor,Last,Rules);
        int32 B0=L->Pick({S1,S2},Cursor,-1,Rules);
        if (I && A0!=Last) ++Sticky;
        if (I && B0!=Prev) ++Base;
        Last=A0;Prev=B0;
    }
    T.Near(TEXT("raw selection switches 240 samples"),Base,239);
    T.Near(TEXT("held selection switches 240 samples"),Sticky,0);
    T.Near(TEXT("real switch"),L->Pick({S1,S2},P(117,80),8,Rules),4);
    T.Near(TEXT("depth tie"),L->Pick({S2,S1},P(110,80),-1,Rules),8);
    S2.Depth=5;
    T.Near(TEXT("stable id tie"),L->Pick({S1,S2},P(110,80),-1,Rules),4);
    T.Near(TEXT("exit radius"),L->Pick({S1,S2},P(177,80),4,Rules),-1);
    Rules.Cycle=1;
    T.Near(TEXT("cycle"),L->Pick({S1,S2},P(121,80),4,Rules),8);
    S2.bAvailable=false;
    T.Near(TEXT("invalidated held point"),L->Pick({S1,S2},P(121,80),4,{}),8);
    UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_PICK baseline=%d held=%d samples=240"),Base,Sticky);
}
static void StructureChecks(FCheck& T,ASpanMode& Mode)
{
    USpanStressComponent* S=Mode.Bridge;
    FString Error;
    TArray<FSpanJoint> J={Node(1,V::ZeroVector,true),Node(2,V(400,0,0))};
    FSpanMember M=Beam(10,1,2);
    T.Yes(TEXT("unconfigured solver"),!S->Evaluate({}).bValid);
    T.Yes(TEXT("build cantilever"),S->SetFrame(J,{M},Down(),Error));
    auto R=S->Evaluate({Load(2,V(0,0,-10))});
    T.Yes(TEXT("cantilever valid and safe"),R.bValid && R.bSafe);
    if (!R.bValid) return;
    T.Near(TEXT("cantilever root force kN"),R.Joints[0].ReactionKN.Z,10.);
    T.Near(TEXT("cantilever root moment kNm"),R.Joints[0].ReactionKNm.Y,-40.);
    T.Near(TEXT("cantilever deflection cm"),R.Joints[1].OffsetCm.Z,-100.*10.*64./15000.);
    T.Near(TEXT("cantilever tip rotation"),R.Joints[1].RotationRad.Y,10.*16./10000.);
    T.Near(TEXT("cantilever ratio"),R.PeakRatio,2./3.);
    T.Near(TEXT("cantilever root critical"),R.Members[0].PeakAlpha,0.);
    R=S->Evaluate({Load(2,V(-23,0,0))});
    T.Near(TEXT("axial shortening cm"),R.Joints[1].OffsetCm.X,-23.*400./200000.);
    T.Near(TEXT("compression signed"),R.Members[0].AxialKN,-23.);
    T.Yes(TEXT("compression limit"),R.Members[0].Limit==ESpanLimit::Compression);
    R=S->Evaluate({Load(2,V(2,0,0))});
    T.Yes(TEXT("tension limit"),R.Members[0].Limit==ESpanLimit::Tension);
    R=S->Evaluate({Load(10,V(0,0,-20),.25)});
    T.Near(TEXT("member load reaction"),R.Joints[0].ReactionKN.Z,20.);
    T.Near(TEXT("member load root moment"),R.Members[0].BendingKNm,20.);
    T.Near(TEXT("off node load deflection"),R.Joints[1].OffsetCm.Z,-100.*20.*11./30000.);
    T.Yes(TEXT("reject missing member load"),!S->Evaluate({Load(11,V(0,0,-2),.5)}).bValid);
    T.Yes(TEXT("reject alpha"),!S->Evaluate({Load(10,V(0,0,-2),1.2)}).bValid);
    T.Yes(TEXT("reject missing joint load"),!S->Evaluate({Load(5,V(0,0,1))}).bValid);
    const int64 Rev=S->GetRevision();
    R=S->Evaluate({Load(10,V(60,-14,-85),0.)});
    T.Near(TEXT("load at fixed end does not enter member"),R.PeakRatio,0.);
    T.Near(TEXT("fixed end carries full reaction"),R.Joints[0].ReactionKN.Z,85.);
    R=S->Evaluate({Load(10,V(0,0,-10),1.)});
    T.Near(TEXT("member end equals free joint"),R.Members[0].BendingKNm,40.);
    R=S->Evaluate({Load(10,V(44,-10,-156),.6),Load(10,V(-44,10,156),.6)});
    T.Near(TEXT("coincident loads superpose before recovery"),R.PeakRatio,0.);
    TArray<FSpanLoadCase> Sweep;
    for (double Force : {0.,10.,15.,16.,20.,20.,0.}) Sweep.Emplace_GetRef().Loads={Load(2,V(0,0,-Force))};
    const int64 Version=S->GetRevision();
    FSpanEnvelope Env=S->EvaluateCases(Sweep);
    T.Yes(TEXT("sweep first unsafe strict greater than one"),Env.bValid && !Env.bAllSafe && Env.FirstUnsafeIndex==3);
    T.Yes(TEXT("sweep worst tie first"),Env.WorstIndex==4 && Env.Worst.CriticalId==10 && Env.FirstUnsafe.CriticalId==10);
    T.Near(TEXT("sweep worst ratio"),Env.Worst.PeakRatio,4./3.);
    T.Near(TEXT("sweep first ratio"),Env.FirstUnsafe.PeakRatio,16./15.);
    T.Yes(TEXT("sweep member detail"),Env.MemberPeaks.Num()==1 && Env.MemberPeaks[0].CaseIndex==4 && Env.MemberPeaks[0].State.Id==10);
    T.Yes(TEXT("sweep full curve"),Env.CaseRatios.Num()==7 && Env.CriticalIds.Num()==7 && Env.CaseRatios.Last()==0.);
    Sweep[4].Loads[0].Id=800;
    Env=S->EvaluateCases(Sweep);
    T.Yes(TEXT("sweep invalid late input returns no partial result"),!Env.bValid && Env.CaseRatios.IsEmpty() && !Env.Worst.bValid);
    Sweep.SetNum(3);
    Env=S->EvaluateCases(Sweep);
    T.Yes(TEXT("sweep all safe"),Env.bValid && Env.bAllSafe && Env.FirstUnsafeIndex<0 && !Env.FirstUnsafe.bValid);
    T.Yes(TEXT("sweep empty is not a pass"),!S->EvaluateCases({}).bValid);
    Sweep.SetNum(4097);
    T.Yes(TEXT("sweep budget"),!S->EvaluateCases(Sweep).bValid);
    T.Yes(TEXT("sweep read only"),S->GetRevision()==Version && Env.Revision==Version);
    auto Broken=M;
    Broken.Section.BendingRigidityKNm2=0.;
    T.Yes(TEXT("reject zero rigidity"),!S->SetFrame(J,{Broken},Down(),Error));
    T.Yes(TEXT("reject duplicate member"),!S->SetFrame(J,{M,M},Down(),Error));
    T.Yes(TEXT("reject duplicate joint"),!S->SetFrame({J[0],J[0]},{M},Down(),Error));
    T.Yes(TEXT("reject missing endpoints"),!S->SetFrame({J[0]},{M},Down(),Error));
    T.Yes(TEXT("reject coincident endpoints"),!S->SetFrame({J[0],Node(2,V::ZeroVector)},{M},Down(),Error));
    T.Yes(TEXT("failed edits atomic"),S->GetRevision()==Rev && S->GetMembers().Num()==1);
    M.Section.MassKgPerM=100.;
    S->SetFrame(J,{M},Down(),Error);
    R=S->Evaluate({});
    T.Near(TEXT("uniform load root"),R.Members[0].BendingKNm,.981*8);
    T.Near(TEXT("uniform load tip"),R.Joints[1].OffsetCm.Z,-100.*.981*256./40000.);
    J[1].bFixed=true;
    M.Section.MassKgPerM=0.;
    S->SetFrame(J,{M},Down(),Error);
    R=S->Evaluate({Load(10,V(0,0,-10),.5)});
    T.Near(TEXT("fixed fixed centre reactions"),R.Joints[0].ReactionKN.Z,5.);
    T.Near(TEXT("fixed fixed centre moment"),R.Members[0].BendingKNm,5.);
    R=S->Evaluate({Load(10,V(0,0,-10),.25)});
    T.Near(TEXT("fixed fixed quarter moment"),R.Members[0].BendingKNm,5.625);
    T.Near(TEXT("fixed fixed quarter force"),R.Joints[0].ReactionKN.Z,8.4375);
    // Symmetric double wheel loading. Check the shear jump and the inner section.
    R=S->Evaluate({Load(10,V(0,0,-10),.75),Load(10,V(0,0,-10),.25)});
    T.Near(TEXT("double point moment"),R.Members[0].BendingKNm,7.5);
    T.Near(TEXT("double point shear"),R.Members[0].ShearKN,10.);
    T.Near(TEXT("balanced supports"),(R.Joints[0].ReactionKN+R.Joints[1].ReactionKN).Z,20.);
    // Split the same cantilever into four elements, rotate it arbitrarily and translate to a large world offset.
    FRandomStream Stream(20261229);
    double ForceError=0, MomentError=0, TipError=0, PeakError=0;
    for (int32 K=0;K<128;++K)
    {
        const FQuat Q=FRotator(Stream.FRandRange(-88,88),Stream.FRandRange(-179,179),Stream.FRandRange(-179,179)).Quaternion();
        const V Origin(15500000.,-7000000.,50000.);
        TArray<FSpanJoint> Local;
        TArray<FSpanMember> List;
        for (int32 I=0;I<5;++I)
        {
            Local.Add(Node(10+I,Origin+Q.RotateVector(V(I*100.,0,0)),I==0));
            if (I>0) List.Add(Beam(50+I,9+I,10+I));
        }
        if (K%2) {Algo::Reverse(Local);Algo::Reverse(List);}
        if (!S->SetFrame(Local,List,Down(),Error)){T.Yes(TEXT("random frame"),false);return;}
        R=S->Evaluate({Load(14,Q.RotateVector(V(0,0,-10)))});
        ForceError=FMath::Max(ForceError,V::Dist(R.Joints[0].ReactionKN,Q.RotateVector(V(0,0,10))));
        MomentError=FMath::Max(MomentError,V::Dist(R.Joints[0].ReactionKNm,Q.RotateVector(V(0,-40,0))));
        TipError=FMath::Max(TipError,V::Dist(R.Joints.Last().OffsetCm,Q.RotateVector(V(0,0,-100.*640./15000.))));
        PeakError=FMath::Max(PeakError,FMath::Abs(R.PeakRatio-2./3.));
    }
    T.Near(TEXT("128 rotations max force error"),ForceError,0.);
    T.Near(TEXT("128 rotations max moment error"),MomentError,0.);
    T.Near(TEXT("128 rotations max tip error"),TipError,0.);
    T.Near(TEXT("128 rotations max peak error"),PeakError,0.);
    // A 3D elbow transmits torque about its first leg.
    J={Node(1,V(0,0,0),true),Node(2,V(400,0,0)),Node(3,V(400,200,0))};
    S->SetFrame(J,{M,Beam(11,2,3)},Down(),Error);
    R=S->Evaluate({Load(3,V(0,0,-8))});
    T.Near(TEXT("orthogonal elbow torsion"),R.Members[0].TorsionKNm,16.);
    T.Near(TEXT("orthogonal elbow moment"),R.Members[0].BendingKNm,32.);
    T.Near(TEXT("free joint residual"),R.Joints[1].ReactionKN.Size(),0.);
    const auto Expected=S->GetRevision();
    const TArray<FSpanLoad> Cargo={Load(3,V(0,0,-4)),Load(11,V(0,0,-3),.6)};
    const auto F=S->Forecast(10,Cargo);
    T.Yes(TEXT("remove plus detached island"),F.bComplete && F.Breaks.Num()==2 && F.Breaks[1].Reason==ESpanLimit::Detached);
    T.Yes(TEXT("loads leave with detached pieces"),F.DroppedLoadIndices.Num()==2 && F.Remaining.bSafe);
    T.Yes(TEXT("forecast does not mutate"),Expected==S->GetRevision() && S->GetMembers().Num()==2);
    FSpanForecast Applied;
    T.Yes(TEXT("reject stale removal"),!S->ApplyFailure(Expected-1,10,Cargo,20,Applied));
    T.Yes(TEXT("wave cap atomic"),!S->ApplyFailure(Expected,10,Cargo,0,Applied) && S->GetRevision()==Expected);
    T.Yes(TEXT("committed removal"),S->ApplyFailure(Expected,10,Cargo,20,Applied) && S->GetMembers().IsEmpty());
    T.Yes(TEXT("forecast agrees with commit"),F.Breaks.Num()==Applied.Breaks.Num() && F.Breaks.Last().Id==Applied.Breaks.Last().Id);
    T.Yes(TEXT("unsupported point load"),!S->Evaluate({Load(3,V(0,0,-1))}).bSafe);
    S->SetFrame(J,{M,Beam(11,2,3)},Down(),Error);
    const auto Failure=S->Forecast(-1,{Load(3,V(0,0,-50))});
    T.Yes(TEXT("cascade weakest then detached"),Failure.bComplete && Failure.Breaks.Num()==2 &&
        Failure.Breaks[0].Reason!=ESpanLimit::Detached && Failure.Breaks[1].Reason==ESpanLimit::Detached);
}
static void RouteChecks(FCheck& T,ASpanMode& Mode)
{
    for (int32 I=0;I<Stages;++I)
    {
        FRoute Map; Map.Init(I);
        const FString Label=FString::Printf(TEXT("pass %d "),I+1);
        auto Start=Map.Survey(Mode.Bridge,Map.Initial);
        auto Good=Map.Survey(Mode.Bridge,Map.Solution);
        FPlan Bare=Map.Solution;
        Bare.RemoveAll([](const FPiece& Piece){return Piece.Tool==Brace;});
        for (auto& P0:Bare) P0.Tool=Deck;
        const auto Unsafe=Map.Survey(Mode.Preview,Bare);
        UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_ROUTE %d initial=%d gap=%d bare=%.5f step=%d solution=%.5f critical=%d step=%d cost=%d budget=%d"),
            I+1,int(Start.Pass()),Start.Gap,Unsafe.Peak,Unsafe.FirstUnsafe,Good.Peak,Good.Critical,Good.PeakStep,Map.Cost(Map.Solution),Map.Budget);
        T.Yes(Label+TEXT("needs work"),Start.bReady && !Start.Pass());
        T.Yes(Label+TEXT("unsafe bare"),Unsafe.bReady && Unsafe.bConnected && !Unsafe.Pass());
        T.Yes(Label+TEXT("valid solution"),Good.Pass());
        T.Yes(Label+TEXT("within budget"),Map.Cost(Map.Solution)<=Map.Budget);
        T.Yes(Label+TEXT("registry"),Mode.Latch->Restore(Map.Sockets,Map.Links(Map.Solution)));
        FString CSV=TEXT("station,truck_x_cm,bare_ratio,braced_ratio,bare_critical,braced_critical\n");
        double MaxGood=0,MaxBare=0;
        for (int32 K=0;K<=Map.EndStep();++K)
        {
            auto Loads=Map.Loads(Map.XAt(K));
            auto G=Mode.Bridge->Evaluate(Loads);
            auto B=Mode.Preview->Evaluate(Loads);
            MaxGood=FMath::Max(MaxGood,G.PeakRatio);
            MaxBare=FMath::Max(MaxBare,B.PeakRatio);
            CSV+=FString::Printf(TEXT("%d,%.1f,%.8f,%.8f,%d,%d\n"),K,Map.XAt(K),B.PeakRatio,G.PeakRatio,B.CriticalId,G.CriticalId);
        }
        T.Near(Label+TEXT("peak matches replay"),Good.Peak,MaxGood);
        T.Near(Label+TEXT("bare matches replay"),Unsafe.Peak,MaxBare);
        if (I>=2 && FParse::Param(FCommandLine::Get(),TEXT("SpanTune")))
        {
            FString Profile=TEXT("level,wind,y,lower,steel,peak,critical,limit,bend,torsion,axial,shear,cost\n");
            for (double W0:{1.,.75,.5,.35,.0})
            for (double Y0:{1.,.7,.4,0.})
            for (int32 L=0;L<2;++L)
            for (int32 K=0;K<=5;++K)
            {
                FRoute Trial=Map;
                Trial.Wind*=W0;
                for (auto& J0:Trial.Joints) J0.Position.Y*=Y0;
                auto Design=Trial.Solution;
                Design.RemoveAll([&](const FPiece& Item){return Item.A==Row || (Item.A==Row+Trial.N-1 && Item.B==Row+Trial.N);});
                for (auto& Piece:Design) if (Piece.Tool==Girder) Piece.Tool=Deck;
                if (L)
                {
                    Design.Emplace(Row,Row+1);Design.Emplace(Row+Trial.N-1,Row+Trial.N);
                }
                for (auto& Piece:Design) if (Piece.Tool==Deck)
                {
                    const int32 A=Piece.A;
                    if ((K==1 && (A==0 || A==Trial.N-1)) ||
                        (K==2 && (A<2 || A>=Trial.N-2)) ||
                        (K==3 && (A==Trial.N/2 || A==Trial.N/2-1)) ||
                        (K==4 && (A>0 && A<Trial.N-1)) || K==5) Piece.Tool=Girder;
                }
                auto Test=Trial.Survey(Mode.Preview,Design);
                for (auto& State:Test.Worst.Members) if (State.Id==Test.Critical)
                {
                    Profile+=FString::Printf(TEXT("%d,%.2f,%.2f,%d,%d,%.6f,%d,%d,%.3f,%.3f,%.3f,%.3f,%d\n"),
                        I+1,W0,Y0,L,K,Test.Peak,State.Id,int(State.Limit),State.BendingKNm,State.TorsionKNm,State.AxialKN,State.ShearKN,Trial.Cost(Design));
                }
            }
            FFileHelper::SaveStringToFile(Profile,*(Mode.Out/FString::Printf(TEXT("Sensitivity%d.csv"),I+1)),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        }
        const FString Path=Mode.Out/FString::Printf(TEXT("Route%d.csv"),I+1);
        T.Yes(Label+TEXT("written"),FFileHelper::SaveStringToFile(CSV,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
    }
}
bool RunSuite(ASpanMode& Mode)
{
    FCheck T;
    LatchChecks(T,Mode);
    StructureChecks(T,Mode);
    RouteChecks(T,Mode);
    const bool Saved=FFileHelper::SaveStringToFile(T.Rows,*(Mode.Out/TEXT("Checks.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_CHECKS tests=%d failures=%d"),T.Count,T.Failures);
    return Saved && T.Failures==0;
}
} // namespace Ridge
