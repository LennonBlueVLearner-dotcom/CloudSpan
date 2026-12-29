#include "SpanStressComponent.h"

namespace SpanCalc
{
using V=FVector;
constexpr int32 MaxJoints=512;
constexpr int32 MaxMembers=1536;
constexpr int32 MaxLoads=4096;
constexpr int64 MaxEntries=1500000;
constexpr int64 MaxFactorOps=48000000;
constexpr double Threshold=1.+1.e-8;
constexpr double MaxNumber=1.e12;

static bool GoodSection(const FSpanSection& S)
{
    auto Good=[](double A){return A>1.e-8 && A<=MaxNumber;};
    return S.MassKgPerM>=0. && S.MassKgPerM<=1.e7 && Good(S.AxialRigidityKN) &&
        Good(S.BendingRigidityKNm2) && Good(S.TorsionalRigidityKNm2) && Good(S.TensionKN) &&
        Good(S.CompressionKN) && Good(S.ShearKN) && Good(S.BendingKNm) && Good(S.TorsionKNm);
}

// Symmetric skyline storage. Scaling keeps displacement and rotation pivots comparable.
struct FProfile
{
    TArray<int32> First, Base;
    TArray<double> L, D;
    void Init(int32 N)
    {
        First.SetNumUninitialized(N);
        for (int32 I=0;I<N;++I) First[I]=I;
    }
    void Block(int32 A,int32 B)
    {
        if (A<0) return;
        for (int32 I=A;I<A+6;++I)
            First[I]=FMath::Min(First[I],B<0 ? A : FMath::Min(A,B));
    }
    bool Reserve()
    {
        int64 Footprint=0, Cost=0;
        for (int32 I=0;I<First.Num();++I)
        {
            Base.Add(int32(Footprint)-First[I]);
            const int64 W=I-First[I]+1;
            Footprint+=W;
            Cost+=W*(W+1)/2;
            if (Footprint>MaxEntries || Cost>MaxFactorOps) return false;
        }
        L.SetNumZeroed(int32(Footprint));
        return true;
    }
    double& At(int32 I,int32 J){return L[Base[I]+J];}
    bool Factor()
    {
        const int32 N=First.Num();
        D.SetNumUninitialized(N);
        for (int32 I=0;I<N;++I)
        {
            if (!(At(I,I)>0.)) return false;
            D[I]=1./FMath::Sqrt(At(I,I));
        }
        for (int32 I=0;I<N;++I)
        {
            for (int32 J=First[I];J<=I;++J)
            {
                double S=At(I,J)*D[I]*D[J];
                for (int32 K=FMath::Max(First[I],First[J]);K<J;++K)
                    S-=L[Base[I]+K]*L[Base[J]+K];
                if (I==J)
                {
                    if (!(S>1.e-11) || !FMath::IsFinite(S)) return false;
                    At(I,I)=FMath::Sqrt(S);
                }
                else At(I,J)=S/At(J,J);
            }
        }
        return true;
    }
    void Solve(TArray<double>& X) const
    {
        for (int32 I=0;I<X.Num();++I)
        {
            double S=X[I]*D[I];
            for (int32 J=First[I];J<I;++J) S-=L[Base[I]+J]*X[J];
            X[I]=S/L[Base[I]+I];
        }
        for (int32 I=X.Num()-1;I>=0;--I)
        {
            const double S=X[I]/L[Base[I]+I];
            for (int32 J=First[I];J<I;++J) X[J]-=L[Base[I]+J]*S;
            X[I]=D[I]*S;
        }
    }
};

struct FPoint
{
    double T=0;
    V Force=V::ZeroVector;
};
struct FCase
{
    V End[4]{V::ZeroVector,V::ZeroVector,V::ZeroVector,V::ZeroVector};
    TArray<FPoint,TInlineAllocator<2>> Points;
};
static V CrossX(const V& F){return V(0,-F.Z,F.Y);}
static V Transverse(const V& F){return V(0,F.Y,F.Z);}

// One Euler-Bernoulli space frame, six DOFs at each end.
// Local DOF order = {axial, y, z, twist, ry, rz} for A then B.
struct FElement
{
    int32 A=0,B=0;
    double Length=0.;
    V Basis[3];
    V Weight;
    double K[12][12]{};
    bool bActive=false;
    V Local(V W) const {return V(Basis[0]|W,Basis[1]|W,Basis[2]|W);}
    V World(V P) const {return Basis[0]*P.X+Basis[1]*P.Y+Basis[2]*P.Z;}

    void Build(V Delta,V Gravity,const FSpanSection& S)
    {
        bActive=true;
        Length=Delta.Size();
        Basis[0]=Delta/Length;
        Basis[1]=((FMath::Abs(Basis[0].Z)<.95?V::UpVector:V::RightVector)^Basis[0]).GetSafeNormal();
        Basis[2]=Basis[0]^Basis[1];
        Weight=Local(Gravity)*(.001*S.MassKgPerM);
        auto Spring=[&](int32 I,double K0)
        {
            K[I][I]=K[I+6][I+6]=K0;
            K[I][I+6]=K[I+6][I]=-K0;
        };
        Spring(0,S.AxialRigidityKN/Length);
        Spring(3,S.TorsionalRigidityKNm2/Length);
        auto Plane=[&](int32 Offset,int32 Rotation,double Sign)
        {
            const double H=S.BendingRigidityKNm2/Length;
            const double P=12.*H/(Length*Length), Q=Sign*6.*H/Length;
            const double Block[4][4]={{P,Q,-P,Q},{Q,4*H,-Q,2*H},{-P,-Q,P,-Q},{Q,2*H,-Q,4*H}};
            const int32 Id[4]={Offset,Rotation,Offset+6,Rotation+6};
            for (int R=0;R<4;++R)
                for (int C=0;C<4;++C) K[Id[R]][Id[C]]=Block[R][C];
        };
        Plane(1,5,1.);
        Plane(2,4,-1.);
    }
    void Assemble(FProfile& M,int32 IA,int32 IB) const
    {
        const int32 Offset[4]={IA,IA+3,IB,IB+3};
        for (int32 R=0;R<4;++R)
        for (int32 C=0;C<4;++C)
        {
            if ((R<2?IA:IB)<0 || (C<2?IA:IB)<0 || Offset[R]<Offset[C]) continue;
            for (int32 I=0;I<3;++I)
            for (int32 J=0;J<3;++J)
            {
                if (Offset[R]+I < Offset[C]+J) continue;
                double Sum=0;
                for (int32 U=0;U<3;++U)
                for (int32 W=0;W<3;++W)
                    Sum+=Basis[U][I]*K[3*R+U][3*C+W]*Basis[W][J];
                M.At(Offset[R]+I,Offset[C]+J)+=Sum;
            }
        }
    }
    void Equivalent(FCase& Case) const
    {
        Case.End[0]=Case.End[2]=Weight*(Length*.5);
        Case.End[1]=CrossX(Weight)*(Length*Length/12.);
        Case.End[3]=-Case.End[1];
        Case.Points.Sort([](const FPoint& X,const FPoint& Y){return X.T<Y.T;});
        // Coincident loads have a single jump in the section diagram, regardless of input order.
        if (Case.Points.Num()>1)
        {
            int32 Count=1;
            for (int32 I=1;I<Case.Points.Num();++I)
            {
                if (Case.Points[Count-1].T==Case.Points[I].T) Case.Points[Count-1].Force+=Case.Points[I].Force;
                else Case.Points[Count++]=Case.Points[I];
            }
            Case.Points.SetNum(Count,EAllowShrinking::No);
        }
        for (const FPoint& P : Case.Points)
        {
            const double T=P.T, U=1.-T;
            const V Axial(P.Force.X,0,0), Side=Transverse(P.Force);
            Case.End[0]+=Axial*U+Side*(U*U*(1.+2.*T));
            Case.End[1]+=CrossX(Side)*(Length*T*U*U);
            Case.End[2]+=Axial*T+Side*(T*T*(1.+2.*U));
            Case.End[3]-=CrossX(Side)*(Length*T*T*U);
        }
    }
    void EndActions(FCase& Case,const FSpanJointState& J,const FSpanJointState& H) const
    {
        const V X[4]={Local(J.OffsetCm)*.01,Local(J.RotationRad),Local(H.OffsetCm)*.01,Local(H.RotationRad)};
        for (int32 R=0;R<12;++R)
        {
            double S=0;
            for (int32 C=0;C<12;++C) S+=K[R][C]*X[C/3][C%3];
            Case.End[R/3][R%3]=S-Case.End[R/3][R%3];
        }
    }

    void Recover(const FSpanSection& S,const FCase& Case,FSpanMemberState& R) const
    {
        auto Check=[&](double Ratio,ESpanLimit Limit,double T)
        {
            if (Ratio>R.Ratio){R.Ratio=Ratio;R.Limit=Limit;R.PeakAlpha=T;}
        };
        auto Visit=[&](V F,V M,double T)
        {
            const double N=-F.X, V0=Transverse(F).Size(), B0=Transverse(M).Size(), T0=FMath::Abs(M.X);
            if (FMath::Abs(N)>FMath::Abs(R.AxialKN)) R.AxialKN=N;
            R.ShearKN=FMath::Max(R.ShearKN,V0);
            R.BendingKNm=FMath::Max(R.BendingKNm,B0);
            R.TorsionKNm=FMath::Max(R.TorsionKNm,T0);
            if (N>0) Check(N/S.TensionKN,ESpanLimit::Tension,T);
            else Check(-N/S.CompressionKN,ESpanLimit::Compression,T);
            Check(V0/S.ShearKN,ESpanLimit::Shear,T);
            Check(B0/S.BendingKNm,ESpanLimit::Bending,T);
            Check(T0/S.TorsionKNm,ESpanLimit::Torsion,T);
        };

        double Prev=0;
        V F=Case.End[0], M=Case.End[1];
        // Between point loads M(u)=M0+P*u+Q*u^2. Its squared norm has at most
        // one interior maximum, where the cubic derivative crosses downwards.
        auto Segment=[&](double End)
        {
            const double Len=(End-Prev)*Length;
            Visit(F,M,Prev);
            if (Len<=0) return;
            const V P=-CrossX(F)*Len, Q=-CrossX(Weight)*(.5*Len*Len);
            const double A3=2.*(Q|Q), A2=3.*(P|Q), A1=(P|P)+2.*(M|Q), A0=(M|P);
            const double Disc=A2*A2-3.*A3*A1;
            if (A3>0 && Disc>0)
            {
                double Lo=FMath::Max(0.,(-A2-FMath::Sqrt(Disc))/(3.*A3));
                double Hi=FMath::Min(1.,(-A2+FMath::Sqrt(Disc))/(3.*A3));
                auto G=[&](double U){return ((A3*U+A2)*U+A1)*U+A0;};
                if (Lo<Hi && G(Lo)>0. && G(Hi)<0.)
                {
                    for (int32 I=0;I<36;++I)
                    {
                        const double U=(Lo+Hi)*.5;
                        if (G(U)>0) Lo=U; else Hi=U;
                    }
                    const double U=(Hi+Lo)*.5;
                    Visit(F+Weight*(U*Len),M+P*U+Q*(U*U),Prev+(End-Prev)*U);
                }
            }
            M+=P+Q;
            F+=Weight*Len;
            Prev=End;
            Visit(F,M,End);
        };
        for (const FPoint& P : Case.Points)
        {
            Segment(P.T);
            F+=P.Force;
        }
        Segment(1.);
    }
};
} // namespace SpanCalc
struct FSpanModel
{
    TArray<FSpanJoint> Joints;
    TArray<FSpanMember> Members;
    TMap<int32,int32> JIndex,MIndex;
    TArray<int32> Offset;
    TArray<bool> Supported;
    TArray<SpanCalc::FElement> Elements;
    SpanCalc::FProfile Matrix;
    FVector Gravity=FVector::ZeroVector;

    bool Build(const TArray<FSpanJoint>& InJ,const TArray<FSpanMember>& InM,FVector InG,FString& Error)
    {
        using namespace SpanCalc;
        auto Fail=[&](const TCHAR* Message){Error=Message;return false;};
        if (InJ.Num()>MaxJoints || InM.Num()>MaxMembers) return Fail(TEXT("Frame exceeds the joint/member budget"));
        if (InG.ContainsNaN() || InG.Size()>1.e5) return Fail(TEXT("Invalid gravity"));
        Gravity=InG;
        Joints=InJ; Members=InM;
        Joints.Sort([](const FSpanJoint& A,const FSpanJoint& B){return A.Id<B.Id;});
        Members.Sort([](const FSpanMember& A,const FSpanMember& B){return A.Id<B.Id;});
        const int32 N=Joints.Num();
        TArray<TArray<int32>> Neighbours;
        Neighbours.SetNum(N);
        TArray<int32> Queue;
        Supported.Init(false,N);
        for (int32 I=0;I<N;++I)
        {
            const FSpanJoint& P=Joints[I];
            if (P.Id<0 || JIndex.Contains(P.Id) || P.Position.ContainsNaN()) return Fail(TEXT("Invalid or duplicate joint"));
            JIndex.Add(P.Id,I);
            if (P.bFixed){Supported[I]=true;Queue.Add(I);}
        }
        Elements.SetNum(Members.Num());
        for (int32 I=0;I<Members.Num();++I)
        {
            const FSpanMember& M=Members[I];
            if (M.Id<0 || MIndex.Contains(M.Id) || !JIndex.Contains(M.A) || !JIndex.Contains(M.B) || M.A==M.B)
                return Fail(TEXT("Member has an invalid id or joint reference"));
            if (!GoodSection(M.Section)) return Fail(TEXT("Invalid section properties"));
            MIndex.Add(M.Id,I);
            FElement& E=Elements[I];
            E.A=JIndex[M.A]; E.B=JIndex[M.B];
            const double Cm=V::Dist(Joints[E.A].Position,Joints[E.B].Position);
            if (!(Cm>=1. && Cm<=100000.)) return Fail(TEXT("Member length outside [1,100000] cm"));
            Neighbours[E.A].AddUnique(E.B);
            Neighbours[E.B].AddUnique(E.A);
        }
        // Isolated subgraphs have no boundary conditions. Exclude them before factorization.
        for (int32 H=0;H<Queue.Num();++H)
        {
            for (int32 J : Neighbours[Queue[H]]) if (!Supported[J]) {Supported[J]=true; Queue.Add(J);}
        }
        // Reverse Cuthill-McKee on free joints. Stable ids settle equal-degree ties.
        TArray<int32> Free;
        for (int32 I=0;I<N;++I) if (Supported[I] && !Joints[I].bFixed) Free.Add(I);
        auto Before=[&](int32 A,int32 B)
        {
            const int32 NA=Neighbours[A].Num(), NB=Neighbours[B].Num();
            return NA==NB ? A<B : NA<NB;
        };
        Free.Sort(Before);
        TArray<bool> Seen;
        Seen.Init(false,N);
        Queue.Reset();
        for (int32 I : Free)
        {
            if (Seen[I]) continue;
            const int32 Start=Queue.Add(I);
            Seen[I]=true;
            for (int32 K=Start;K<Queue.Num();++K)
            {
                TArray<int32,TInlineAllocator<8>> Next;
                for (int32 J : Neighbours[Queue[K]])
                {
                    if (Joints[J].bFixed || Seen[J]) continue;
                    Seen[J]=true;
                    Next.Add(J);
                }
                Next.Sort(Before);
                Queue.Append(Next);
            }
        }
        Offset.Init(-1,N);
        for (int32 I=0;I<Queue.Num();++I) Offset[Queue[I]]=6*(Queue.Num()-1-I);
        Matrix.Init(6*Queue.Num());
        for (int32 I=0;I<Members.Num();++I)
        {
            FElement& E=Elements[I];
            if (!Supported[E.A]) continue;
            E.Build((Joints[E.B].Position-Joints[E.A].Position)*.01,Gravity,Members[I].Section);
            Matrix.Block(Offset[E.A],Offset[E.B]);
            Matrix.Block(Offset[E.B],Offset[E.A]);
        }
        if (!Matrix.Reserve()) return Fail(TEXT("Factor budget exceeded. Split independent islands."));
        for (const FElement& E : Elements) if (E.bActive) E.Assemble(Matrix,Offset[E.A],Offset[E.B]);
        if (!Matrix.Factor()) return Fail(TEXT("Ill-conditioned frame. Check stiffness and length ranges."));
        Error.Reset();
        return true;
    }

    bool ValidLoads(const TArray<FSpanLoad>& Loads) const
    {
        if (Loads.Num()>SpanCalc::MaxLoads) return false;
        for (const FSpanLoad& P : Loads)
        {
            if (P.ForceKN.ContainsNaN() || P.ForceKN.Size()>1.e8) return false;
            if (P.bOnMember)
            {
                if (!MIndex.Contains(P.Id) || !(P.Alpha>=0. && P.Alpha<=1.)) return false;
            }
            else if (!JIndex.Contains(P.Id)) return false;
        }
        return true;
    }
    FSpanReport Solve(const TArray<FSpanLoad>& Loads,int64 Version) const
    {
        using namespace SpanCalc;
        FSpanReport R;
        R.Revision=Version;
        if (!ValidLoads(Loads)){R.Error=TEXT("Invalid load, id or load budget");return R;}
        R.Joints.SetNum(Joints.Num());
        R.Members.SetNum(Members.Num());
        TArray<FCase> Cases;
        Cases.SetNum(Members.Num());
        TArray<double> X;
        X.SetNumZeroed(Matrix.First.Num());
        auto AssembleForce=[&](int32 J,int32 Shift,V F)
        {
            if (Offset[J]<0) return;
            const int32 Base=Offset[J]+Shift;
            for (int32 C=0;C<3;++C) X[Base+C]+=F[C];
        };
        auto JointLoad=[&](int32 I,const V& Force)
        {
            if (!Supported[I]) R.UnsupportedJointLoads.AddUnique(Joints[I].Id);
            else
            {
                AssembleForce(I,0,Force);
                R.Joints[I].ReactionKN-=Force;
            }
        };
        for (const FSpanLoad& P : Loads)
        {
            if (!P.bOnMember) {JointLoad(JIndex[P.Id],P.ForceKN);continue;}
            const int32 I=MIndex[P.Id];
            const FElement& E=Elements[I];
            if (!E.bActive) continue;
            // A load exactly on a joint creates no extra section on the outside of the member.
            if (P.Alpha==0.) JointLoad(E.A,P.ForceKN);
            else if (P.Alpha==1.) JointLoad(E.B,P.ForceKN);
            else Cases[I].Points.Add(FPoint{P.Alpha,E.Local(P.ForceKN)});
        }
        for (int32 I=0;I<Members.Num();++I)
        {
            const FElement& E=Elements[I];
            FSpanMemberState& State=R.Members[I];
            State.Id=Members[I].Id;
            if (!E.bActive)
            {
                R.DetachedIds.Add(State.Id);
                State.Limit=ESpanLimit::Detached;
                continue;
            }
            E.Equivalent(Cases[I]);
            for (int32 K=0;K<4;++K)
                AssembleForce(K<2?E.A:E.B,3*(K%2),E.World(Cases[I].End[K]));
        }
        Matrix.Solve(X);
        for (int32 I=0;I<Joints.Num();++I)
        {
            FSpanJointState& J=R.Joints[I];
            J.Id=Joints[I].Id;
            J.bSupported=Supported[I];
            const int32 O=Offset[I];
            if (O<0) continue;
            J.OffsetCm=V(X[O],X[O+1],X[O+2])*100.;
            J.RotationRad=V(X[O+3],X[O+4],X[O+5]);
            if (J.OffsetCm.ContainsNaN() || J.RotationRad.ContainsNaN())
            {
                R.Error=TEXT("Non-finite displacement");
                return R;
            }
            R.MaxJointOffsetCm=FMath::Max(R.MaxJointOffsetCm,J.OffsetCm.Size());
        }
        for (int32 I=0;I<Members.Num();++I)
        {
            const FElement& E=Elements[I];
            if (!E.bActive) continue;
            FCase& C=Cases[I];
            E.EndActions(C,R.Joints[E.A],R.Joints[E.B]);
            R.Joints[E.A].ReactionKN+=E.World(C.End[0]);
            R.Joints[E.A].ReactionKNm+=E.World(C.End[1]);
            R.Joints[E.B].ReactionKN+=E.World(C.End[2]);
            R.Joints[E.B].ReactionKNm+=E.World(C.End[3]);
            FSpanMemberState& State=R.Members[I];
            E.Recover(Members[I].Section,C,State);
            if (!FMath::IsFinite(State.Ratio)){R.Error=TEXT("Non-finite force");return R;}
            if (State.Ratio>R.PeakRatio)
            {
                // Preserve the lower id for numerical ties.
                if (State.Ratio-R.PeakRatio>1.e-10 || R.CriticalId<0 || (R.PeakRatio<=Threshold && State.Ratio>Threshold))
                    R.CriticalId=State.Id;
                R.PeakRatio=State.Ratio;
            }
        }
        R.bValid=true;
        R.bSafe=R.DetachedIds.IsEmpty() && R.UnsupportedJointLoads.IsEmpty() && R.PeakRatio<=Threshold;
        return R;
    }
};

bool USpanStressComponent::SetFrame(const TArray<FSpanJoint>& Joints,const TArray<FSpanMember>& Members,
    FVector GravityMps2,FString& Error)
{
    TSharedPtr<FSpanModel> Next=MakeShared<FSpanModel>();
    if (!Next->Build(Joints,Members,GravityMps2,Error)) return false;
    Model=MoveTemp(Next);
    ++Revision;
    return true;
}

TArray<FSpanMember> USpanStressComponent::GetMembers() const
{
    return Model.IsValid()?Model->Members:TArray<FSpanMember>();
}

FSpanReport USpanStressComponent::Evaluate(const TArray<FSpanLoad>& Loads) const
{
    if (Model.IsValid()) return Model->Solve(Loads,Revision);
    FSpanReport R;
    R.Error=TEXT("No frame. Call SetFrame first.");
    return R;
}

FSpanEnvelope USpanStressComponent::EvaluateCases(const TArray<FSpanLoadCase>& Cases) const
{
    auto Invalid=[this](const FString& Message)
    {
        FSpanEnvelope InvalidResult;
        InvalidResult.Error=Message;
        InvalidResult.Revision=Revision;
        return InvalidResult;
    };
    if (!Model) return Invalid(TEXT("No frame. Call SetFrame first."));
    const int64 N=Cases.Num();
    if (!N || N>4096 || N*(Model->Joints.Num()+Model->Members.Num())>300000 ||
        N*Model->Matrix.L.Num()>24000000)
        return Invalid(TEXT("Empty sweep or work budget exceeded. Split the cases into smaller batches."));
    int64 LoadCount=0;
    for (int32 I=0;I<Cases.Num();++I)
    {
        LoadCount+=Cases[I].Loads.Num();
        if (LoadCount>262144 || !Model->ValidLoads(Cases[I].Loads))
            return Invalid(FString::Printf(TEXT("Invalid load or load budget at case %d"),I));
    }
    FSpanEnvelope R;
    R.Revision=Revision;
    R.CaseRatios.Reserve(Cases.Num());
    R.CriticalIds.Reserve(Cases.Num());
    R.MemberPeaks.SetNum(Model->Members.Num());
    for (int32 I=0;I<Cases.Num();++I)
    {
        FSpanReport S=Model->Solve(Cases[I].Loads,Revision);
        if (!S.bValid) return Invalid(FString::Printf(TEXT("Case %d: %s"),I,*S.Error));
        if (!S.bSafe && R.FirstUnsafeIndex<0)
        {
            R.FirstUnsafeIndex=I;
            R.FirstUnsafe=S;
        }
        R.CaseRatios.Add(S.PeakRatio);
        R.CriticalIds.Add(S.CriticalId);
        for (int32 K=0;K<S.Members.Num();++K)
        {
            FSpanMemberPeak& P=R.MemberPeaks[K];
            if (P.CaseIndex<0 || S.Members[K].Ratio>P.State.Ratio)
            {
                P.CaseIndex=I;
                P.State=S.Members[K];
            }
        }
        if (R.WorstIndex<0 || S.PeakRatio>R.Worst.PeakRatio)
        {
            R.WorstIndex=I;
            R.Worst=MoveTemp(S);
        }
    }
    R.bValid=true;
    R.bAllSafe=R.FirstUnsafeIndex<0;
    return R;
}

FSpanForecast USpanStressComponent::Simulate(int32 RemoveId,const TArray<FSpanLoad>& Loads,int32 MaxWaves,TSharedPtr<FSpanModel>& Final) const
{
    FSpanForecast R;
    R.BasedOnRevision=Revision;
    if (!Model || !Model->ValidLoads(Loads) || RemoveId < -1 || (RemoveId>=0 && !Model->MIndex.Contains(RemoveId)) ||
        MaxWaves<0 || MaxWaves>128)
    {
        R.Error=TEXT("Missing frame, invalid load/removal or wave budget");
        return R;
    }
    Final=Model;
    TSet<int32> Lost;
    int32 Wave=0;
    if (RemoveId>=0)
    {
        FSpanBreak B;
        B.Id=RemoveId; B.Reason=ESpanLimit::Removed;
        R.Breaks.Add(B);
        Lost.Add(B.Id);
    }
    for (;;)
    {
        if (!Lost.IsEmpty())
        {
            TArray<FSpanMember> Remaining;
            for (const FSpanMember& M : Model->Members) if (!Lost.Contains(M.Id)) Remaining.Add(M);
            Final=MakeShared<FSpanModel>();
            if (!Final->Build(Model->Joints,Remaining,Model->Gravity,R.Error)) return R;
        }
        TArray<FSpanLoad> Active;
        R.DroppedLoadIndices.Reset();
        for (int32 I=0;I<Loads.Num();++I)
        {
            const FSpanLoad& P=Loads[I];
            if (P.bOnMember?Lost.Contains(P.Id):!Final->Supported[Final->JIndex[P.Id]])
                R.DroppedLoadIndices.Add(I);
            else Active.Add(P);
        }
        R.Remaining=Final->Solve(Active,Revision);
        if (!R.Remaining.bValid){R.Error=R.Remaining.Error;return R;}
        if (R.Remaining.bSafe){R.bComplete=true;return R;}
        if (Wave>=MaxWaves){R.Error=TEXT("Wave limit reached. No changes committed.");return R;}
        ++Wave;
        if (R.Remaining.DetachedIds.Num())
        {
            for (int32 Id : R.Remaining.DetachedIds)
            {
                FSpanBreak B;
                B.Id=Id;B.Wave=Wave;B.Reason=ESpanLimit::Detached;
                Lost.Add(Id);
                R.Breaks.Add(B);
            }
        }
        else
        {
            const int32 Id=R.Remaining.CriticalId;
            if (Id<0){R.Error=TEXT("No failure candidate");return R;}
            const FSpanMemberState& S=R.Remaining.Members[Final->MIndex[Id]];
            FSpanBreak B;
            B.Id=Id;B.Wave=Wave;B.Reason=S.Limit;B.Ratio=S.Ratio;B.Alpha=S.PeakAlpha;
            Lost.Add(Id);
            R.Breaks.Add(B);
        }
    }
}

FSpanForecast USpanStressComponent::Forecast(int32 RemoveId,const TArray<FSpanLoad>& Loads,int32 MaxWaves) const
{
    TSharedPtr<FSpanModel> Temp;
    return Simulate(RemoveId,Loads,MaxWaves,Temp);
}

bool USpanStressComponent::ApplyFailure(int64 ExpectedRevision,int32 RemoveId,const TArray<FSpanLoad>& Loads,
    int32 MaxWaves,FSpanForecast& Result)
{
    if (ExpectedRevision!=Revision)
    {
        Result=FSpanForecast();
        Result.Error=TEXT("Stale revision");
        return false;
    }
    TSharedPtr<FSpanModel> Next;
    Result=Simulate(RemoveId,Loads,MaxWaves,Next);
    if (!Result.bComplete) return false;
    if (!Result.Breaks.IsEmpty())
    {
        Model=MoveTemp(Next);
        Result.Remaining.Revision=++Revision;
    }
    return true;
}
