#include "RidgeRoute.h"

namespace Ridge
{
int32 FRoute::Find(const FPlan& Plan,int32 Id)
{
    return Plan.IndexOfByPredicate([&](const FPiece& S){return S.Id()==Id;});
}

void FRoute::Init(int32 Stage)
{
    *this=FRoute();
    Level=FMath::Clamp(Stage,0,Stages-1);
    const int32 Counts[]={4,6,7,8};
    const double Parcel[]={2100.,3000.,3900.,4700.};
    const double Crosswind[]={0.,0.,.14,.22};
    const TCHAR* Titles[]={TEXT("松针峡"),TEXT("白桦渡"),TEXT("侧风岭"),TEXT("日落隘口")};
    N=Counts[Level]; Mass=Parcel[Level]; Wind=Crosswind[Level]; Name=Titles[Level];
    for (int32 R=0;R<2;++R)
    for (int32 I=0;I<=N;++I)
    {
        FSpanJoint J;
        J.Id=R*Row+I;
        J.bFixed=I==0 || I==N;
        double H=0., Y=0.;
        if (R)
        {
            H=-340.-Level*30.;
            if (Level==1) H-=45.*FMath::Sin(PI*I/N);
            if (Level==2) Y=I<N/2. ? 125. : -125.;
            if (Level==3)
            {
                H-=90.*FMath::Sin(PI*I/N);
                Y=125.*FMath::Cos(2.*PI*I/N);
            }
        }
        J.Position=V(I*Bay-Half(),Y,H);
        Joints.Add(J);
        FTLAnchor A;
        A.Id=J.Id; A.Position=J.Position;
        A.Accepts=R?1:3; A.Capacity=6;
        Sockets.Add(A);
    }
    for (int32 I=0;I<N;++I)
    {
        if (Level==0 || (I!=N/2 && !(Level>1 && I==N/2-1))) Initial.Emplace(I,I+1,Deck);
        Solution.Emplace(I,I+1,Deck);
    }
    Solution.Emplace(Row,1);
    Solution.Emplace(Row+N,N-1);
    if (Level>0)
    {
        for (int32 I=1;I<N;++I) Solution.Emplace(I,Row+I);
        for (int32 I=1;I<N-1;++I)
        {
            Solution.Emplace(Row+I,Row+I+1);
            if (I<N/2) Solution.Emplace(I,Row+I+1);
            else Solution.Emplace(Row+I,I+1);
        }
    }
    // Keep wind, three-dimensional offsets and material ratings unchanged.
    // Close the lower chord into both abutments and reinforce the critical bays.
    if (Level>=2)
    {
        Solution.Emplace(Row,Row+1);
        Solution.Emplace(Row+N-1,Row+N);
        for (FPiece& Piece:Solution)
        {
            if (Piece.Tool!=Deck) continue;
            const bool Edge=Piece.A==0 || Piece.B==N;
            if (Edge==(Level==2)) Piece.Tool=Girder;
        }
        // Survey crews left both abutments in place; the central bays are up to the player.
        Initial.Emplace(Row,1);
        Initial.Emplace(Row+N,N-1);
        if (Level==3)
        {
            Initial.Emplace(Row,Row+1);
            Initial.Emplace(Row+N-1,Row+N);
            Initial.Emplace(1,Row+1);
            Initial.Emplace(N-1,Row+N-1);
        }
    }
    Budget=Cost(Solution)+(Level==0?3:4);
}

int32 FRoute::Price(const FPiece& Piece) const
{
    if (Piece.Tool!=Brace) return Piece.Tool==Deck?4:11;
    return FMath::CeilToInt(V::Dist(Pos(Piece.A),Pos(Piece.B))/180.);
}
int32 FRoute::Cost(const FPlan& Plan) const
{
    int32 R=0;
    for (const FPiece& P0 : Plan) R+=Price(P0);
    return R;
}
bool FRoute::Allows(const FPiece& Piece) const
{
    const int32 A=Piece.A, B=Piece.B;
    if (A<0 || A>=B || !Has(A) || !Has(B)) return false;
    if (Piece.Tool==Deck || Piece.Tool==Girder) return B<=N && B==A+1;
    if (Piece.Tool!=Brace || B<Row || (Fixed(A)&&Fixed(B))) return false;
    if (A>=Row) return B==A+1;
    return FMath::Abs((B-Row)-A)<=1 && V::Dist(Pos(A),Pos(B))<=740.;
}
FTLPart FRoute::Part(int32 Tool) const
{
    FTLPart P0;
    P0.LocalA=V(-200,0,0); P0.LocalB=V(200,0,0);
    P0.TypeMask=Tool==Brace?1:2;
    P0.MinScale=Tool==Brace?.65:1.;
    P0.MaxScale=Tool==Brace?1.85:1.;
    return P0;
}
FSpanMember FRoute::Member(const FPiece& Piece) const
{
    FSpanMember M;
    M.Id=Piece.Id(); M.A=Piece.A; M.B=Piece.B;
    FSpanSection& S=M.Section;
    if (Piece.Tool==Brace)
    {
        S.MassKgPerM=26; S.AxialRigidityKN=125000.;
        S.BendingRigidityKNm2=730.; S.TorsionalRigidityKNm2=380.;
        S.BendingKNm=23; S.TensionKN=190; S.CompressionKN=155; S.ShearKN=52;
        S.TorsionKNm=16;
    }
    else if (Piece.Tool==Girder)
    {
        S.MassKgPerM=110; S.AxialRigidityKN=240000.;
        S.BendingRigidityKNm2=14600.; S.TorsionalRigidityKNm2=7300.;
        S.BendingKNm=113; S.TorsionKNm=90;
        S.TensionKN=360; S.CompressionKN=300; S.ShearKN=150;
    }
    else
    {
        S.MassKgPerM=60; S.BendingKNm=39;
    }
    return M;
}
TArray<FTLLink> FRoute::Links(const FPlan& Plan) const
{
    TArray<FTLLink> Result;
    for (const FPiece& P0:Plan)
    {
        FTLLink L;
        L.Id=P0.Id(); L.A=P0.A; L.B=P0.B;
        Result.Add(L);
    }
    return Result;
}
bool FRoute::Configure(USpanStressComponent* Stress,const FPlan& Plan) const
{
    TArray<FSpanMember> List;
    for (const FPiece& S : Plan)
    {
        if (!Allows(S)) return false;
        List.Add(Member(S));
    }
    FString Error;
    return Stress->SetFrame(Joints,List,Down(),Error);
}
TArray<FSpanLoad> FRoute::Loads(double X) const
{
    TArray<FSpanLoad> Result;
    for (int32 I=0;I<2;++I)
    {
        const double T=(X+Half()+(I?Axle:-Axle))/Bay;
        if (T<0. || T>N) continue;
        const int32 Segment=FMath::Min(N-1,FMath::FloorToInt(T));
        FSpanLoad L;
        L.bOnMember=true;
        L.Id=Key(Segment,Segment+1);
        L.Alpha=T-Segment;
        L.ForceKN=V(0,Wind,-1.)*(Mass*(I?.42:.58)*.00981);
        Result.Add(L);
    }
    return Result;
}

FSurvey FRoute::Survey(USpanStressComponent* Stress,const FPlan& Plan) const
{
    FSurvey R;
    if (!Configure(Stress,Plan)) return R;
    R.Rest=Stress->Evaluate({});
    if (!R.Rest.bValid) return R;
    R.bReady=true;
    for (int32 I=0;I<N;++I)
    {
        if (Find(Plan,Key(I,I+1))<0){R.Gap=I;break;}
    }
    R.bConnected=R.Gap<0 && R.Rest.DetachedIds.IsEmpty();
    TArray<int32> Steps{0};
    TArray<FSpanLoadCase> Cases;
    Cases.Emplace();
    // Sample only stations with an axle on the bridge. The rest case represents the approaches.
    if (R.bConnected) for (int32 I=1;I<=EndStep();++I)
    {
        const double X=XAt(I);
        if (FMath::Abs(X)>Half()+Axle) continue;
        Steps.Add(I);
        Cases.Emplace_GetRef().Loads=Loads(X);
    }
    FSpanEnvelope Scan=Stress->EvaluateCases(Cases);
    if (!Scan.bValid){R.bReady=false;return R;}
    if (!Scan.bAllSafe)
    {
        R.FirstUnsafe=Steps[Scan.FirstUnsafeIndex];
        for (const auto& S:Scan.FirstUnsafe.Members)
            if (S.Id==Scan.FirstUnsafe.CriticalId) R.FirstAlpha=S.PeakAlpha;
    }
    for (const FSpanMemberPeak& P0: Scan.MemberPeaks) R.MaxById.Add(P0.State.Id,P0.State.Ratio);
    R.Peak=Scan.Worst.PeakRatio;
    R.Critical=Scan.Worst.CriticalId;
    R.PeakStep=Steps[Scan.WorstIndex];
    R.Worst=MoveTemp(Scan.Worst);
    return R;
}
} // namespace Ridge
