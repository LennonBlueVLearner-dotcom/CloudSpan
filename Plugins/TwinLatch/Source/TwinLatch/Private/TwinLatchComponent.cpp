#include "TwinLatchComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Math/RotationMatrix.h"

namespace TwinLatch
{
static uint64 Key(int32 A, int32 B)
{
    return (uint64(uint32(FMath::Min(A,B))) << 32) | uint32(FMath::Max(A,B));
}

static bool ValidPoint(const FTLAnchor& P)
{
    return P.Id >= 0 && P.Accepts > 0 && P.Capacity > 0 &&
        !P.Position.ContainsNaN() && !P.Up.ContainsNaN() && !P.Out.ContainsNaN() &&
        P.MinFacingCos >= -1 && P.MinFacingCos <= 1 &&
        (P.MinFacingCos == -1 || !P.Out.IsNearlyZero());
}

static int32 LongAxis(const FVector& Delta)
{
    const FVector Size=Delta.GetAbs();
    const int32 Long=Size.X>=Size.Y?0:1;
    return Size[Long]>=Size.Z?Long:2;
}

static bool ValidPart(const FTLPart& P)
{
    if (P.LocalA.ContainsNaN() || P.LocalB.ContainsNaN() || P.LocalUp.ContainsNaN()) return false;
    const FVector Delta=P.LocalB-P.LocalA;
    const double L=Delta.Size();
    FVector Error=Delta;
    Error[LongAxis(Delta)]=0.;
    return L>1.e-5 && FMath::IsFinite(L) && (P.bUniformScale || Error.IsNearlyZero(1.e-6)) &&
        P.MinScale > 0 && P.MinScale <= P.MaxScale &&
        FMath::IsFinite(P.MaxScale) && FMath::IsFinite(P.RollDegrees) && P.TypeMask > 0 &&
        (!P.bCheckClearance || (P.HalfWidthCm > 0 && P.HalfWidthCm < 1.e6 &&
            P.HalfHeightCm > 0 && P.HalfHeightCm < 1.e6 && P.EndInsetCm >= 0 &&
            FMath::IsFinite(P.EndInsetCm) && P.Channel < ECC_MAX));
}

static FVector FrameUp(const FVector& X, const FTLAnchor& A, const FTLAnchor& B)
{
    // If end hints cancel, favour the start socket. Pick a stable fallback for vertical poles.
    const FVector U = FVector::VectorPlaneProject(A.Up.GetSafeNormal(),X).GetSafeNormal();
    FVector V = FVector::VectorPlaneProject(B.Up.GetSafeNormal(),X).GetSafeNormal();
    if ((U|V) < 0) V = -V;
    if (!(U+V).IsNearlyZero()) return (U+V).GetSafeNormal();
    return FMath::Abs(X.Z) < 0.98 ? FVector::UpVector : FVector::RightVector;
}
}

bool UTwinLatchComponent::Restore(const TArray<FTLAnchor>& Points, const TArray<FTLLink>& Links)
{
    TMap<int32,FTLAnchor> P;
    TMap<int32,FTLLink> L;
    TSet<uint64> E;
    TMap<int32,int32> U;
    P.Reserve(Points.Num());
    for (const FTLAnchor& V : Points)
    {
        if (!TwinLatch::ValidPoint(V) || P.Contains(V.Id)) return false;
        P.Add(V.Id,V);
    }
    for (const FTLLink& V : Links)
    {
        const uint64 K = TwinLatch::Key(V.A,V.B);
        if (V.Id < 0 || V.A == V.B || L.Contains(V.Id) || E.Contains(K) ||
            !P.Contains(V.A) || !P.Contains(V.B) ||
            ++U.FindOrAdd(V.A) > P[V.A].Capacity || ++U.FindOrAdd(V.B) > P[V.B].Capacity) return false;
        L.Add(V.Id,V);
        E.Add(K);
    }
    Anchors = MoveTemp(P);
    Occupied = MoveTemp(L);
    Used = MoveTemp(U);
    Edges = MoveTemp(E);
    ++Revision;
    return true;
}

bool UTwinLatchComponent::ReadSocket(USceneComponent* Component, FName SocketName, int32 StableId, FTLAnchor& OutPoint)
{
    OutPoint = FTLAnchor();
    if (!IsValid(Component) || SocketName.IsNone() || !Component->DoesSocketExist(SocketName) || StableId < 0) return false;
    const FTransform Pose = Component->GetSocketTransform(SocketName, RTS_World);
    OutPoint.Id = StableId;
    OutPoint.Position = Pose.GetLocation();
    OutPoint.Out = Pose.GetUnitAxis(EAxis::X);
    OutPoint.Up = Pose.GetUnitAxis(EAxis::Z);
    return TwinLatch::ValidPoint(OutPoint);
}

bool UTwinLatchComponent::ReadPartSockets(USceneComponent* Component, FName SocketA, FName SocketB,
    const FTLPart& Settings, FTLPart& OutPart)
{
    OutPart=Settings;
    if (!IsValid(Component) || SocketA.IsNone() || SocketB.IsNone() || SocketA==SocketB ||
        !Component->DoesSocketExist(SocketA) || !Component->DoesSocketExist(SocketB)) return false;
    OutPart.LocalA=Component->GetSocketTransform(SocketA,RTS_Component).GetLocation();
    OutPart.LocalB=Component->GetSocketTransform(SocketB,RTS_Component).GetLocation();
    return TwinLatch::ValidPart(OutPart);
}

int32 UTwinLatchComponent::FreeSlots(int32 Id) const
{
    const FTLAnchor* P = Anchors.Find(Id);
    return P && P->bEnabled ? P->Capacity - Used.FindRef(Id) : 0;
}

TArray<FTLLink> UTwinLatchComponent::GetLinks() const
{
    TArray<FTLLink> L;
    Occupied.GenerateValueArray(L);
    L.Sort([](const FTLLink& A,const FTLLink& B) { return A.Id < B.Id; });
    return L;
}

int32 UTwinLatchComponent::Pick(const TArray<FTLScreenPoint>& Points, FVector2D Cursor, int32 Previous, FTLPickRules Rules)
{
    if (Cursor.ContainsNaN() || !(Rules.RadiusPx > 0) || !FMath::IsFinite(Rules.RadiusPx) ||
        !FMath::IsFinite(Rules.ExitPx) || !FMath::IsFinite(Rules.SwitchMarginPx)) return -1;
    const double Exit = FMath::Max(Rules.ExitPx,Rules.RadiusPx);
    struct FCandidate { int32 Id; double D, Z; };
    auto Nearer=[](const FCandidate& A,const FCandidate& B)
    {
        if (A.D != B.D) return A.D < B.D;
        return A.Z == B.Z ? A.Id < B.Id : A.Z < B.Z;
    };
    FCandidate Best{-1,MAX_dbl,MAX_dbl}, Held=Best;
    TArray<FCandidate,TInlineAllocator<12>> Candidates;
    for (const FTLScreenPoint& P : Points)
    {
        if (!P.bAvailable || P.Id < 0 || P.Depth < 0 || !FMath::IsFinite(P.Depth) || P.Pixel.ContainsNaN()) continue;
        const double D2 = (P.Pixel-Cursor).SizeSquared();
        if (D2 > Exit*Exit || !FMath::IsFinite(D2)) continue;
        const FCandidate C{P.Id,FMath::Sqrt(D2),P.Depth};
        if (P.Id == Previous) Held = C;
        if (C.D <= Rules.RadiusPx && Nearer(C,Best)) Best = C;
        if (Rules.Cycle > 0 && (C.D <= Rules.RadiusPx || P.Id == Previous)) Candidates.Add(C);
    }
    if (Candidates.Num())
    {
        Candidates.Sort(Nearer);
        const int32 I = Candidates.IndexOfByPredicate([&](const FCandidate& C){return C.Id==Previous;});
        return Candidates[int32((int64(FMath::Max(I,0))+Rules.Cycle)%Candidates.Num())].Id;
    }
    if (Held.Id >= 0 && Held.D <= Best.D + FMath::Max(0.,Rules.SwitchMarginPx)) return Previous;
    return Best.Id;
}

int32 UTwinLatchComponent::PickWorld(APlayerController* Player, FVector2D Cursor, int32 Previous, FTLPickRules Rules,
    const FTLPart& Part, int32 StartId, const TArray<int32>& AllowList, bool bRequireLineOfSight, const TArray<AActor*>& Ignore) const
{
    if (!IsValid(Player) || !GetWorld() || !TwinLatch::ValidPart(Part)) return -1;
    FVector Eye;
    FRotator Rot;
    Player->GetPlayerViewPoint(Eye,Rot);
    TArray<FTLScreenPoint> Projected;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(TwinLatchSight),false);
    Query.AddIgnoredActors(Ignore);
    auto Add = [&](const FTLAnchor& P)
    {
        if (P.Id == StartId || FreeSlots(P.Id) == 0 || !(P.Accepts & Part.TypeMask)) return;
        FTLScreenPoint S;
        if (!Player->ProjectWorldLocationToScreen(P.Position,S.Pixel,true)) return;
        const double Max = FMath::Max(Rules.RadiusPx,Rules.ExitPx);
        if ((S.Pixel-Cursor).SizeSquared() > Max*Max) return;
        if (StartId >= 0 && !Preview(StartId,P.Id,Part,Ignore).IsValid()) return;
        S.Id = P.Id;
        S.Depth = FVector::Dist(Eye,P.Position);
        if (bRequireLineOfSight && S.Depth > 2. && GetWorld()->LineTraceTestByChannel(Eye,
            P.Position+(Eye-P.Position)*(2./S.Depth),ECC_Visibility,Query)) return;
        Projected.Add(S);
    };
    if (AllowList.IsEmpty())
    {
        for (const auto& Pair : Anchors) Add(Pair.Value);
    }
    else
    {
        for (int32 Id : AllowList) if (const FTLAnchor* P=Anchors.Find(Id)) Add(*P);
    }
    return Pick(Projected,Cursor,Previous,Rules);
}

FTLFit UTwinLatchComponent::Preview(int32 A, int32 B, const FTLPart& Part, const TArray<AActor*>& Ignore) const
{
    FTLFit Fit;
    Fit.A=A; Fit.B=B; Fit.Revision=Revision;
    auto Fail = [&](ETLReason Reason){Fit.Reason=Reason; return Fit;};
    if (A==B || !TwinLatch::ValidPart(Part)) return Fail(ETLReason::BadInput);
    const FTLAnchor* P=Anchors.Find(A);
    const FTLAnchor* Q=Anchors.Find(B);
    if (!P || !Q) return Fail(ETLReason::Missing);
    if (!P->bEnabled || !Q->bEnabled) return Fail(ETLReason::Disabled);
    if (!(P->Accepts & Q->Accepts & Part.TypeMask)) return Fail(ETLReason::TypeMismatch);
    if (Edges.Contains(TwinLatch::Key(A,B))) return Fail(ETLReason::Duplicate);
    if (!FreeSlots(A) || !FreeSlots(B)) return Fail(ETLReason::Occupied);

    const FVector D = Q->Position-P->Position;
    Fit.LengthCm = D.Size();
    if (!FMath::IsFinite(Fit.LengthCm) || Fit.LengthCm < 1.e-4) return Fail(ETLReason::Length);
    const FVector X = D/Fit.LengthCm;
    const FVector Local=Part.LocalB-Part.LocalA;
    const int32 Axis=TwinLatch::LongAxis(Local);
    double S=Fit.LengthCm/Local.Size();
    FVector Scale(S);
    if (!Part.bUniformScale)
    {
        FVector Side=Local;
        Side[Axis]=0.;
        const double Axial=Fit.LengthCm*Fit.LengthCm-Side.SizeSquared();
        if (!(Axial>0.)) return Fail(ETLReason::Length);
        S=FMath::Sqrt(Axial)/FMath::Abs(Local[Axis]);
        Scale=FVector::OneVector;
        Scale[Axis]=S;
    }
    const FVector LocalX=(Local*Scale).GetSafeNormal(1.e-16);
    FVector Up=FVector::VectorPlaneProject(Part.LocalUp.GetSafeNormal(),LocalX);
    if (Up.IsNearlyZero()) Up=FMath::Abs(LocalX.Z)<.98 ? FVector::UpVector : FVector::RightVector;
    const FQuat Source=FRotationMatrix::MakeFromXZ(LocalX,Up).ToQuat();
    const FQuat Target=FQuat(X,FMath::DegreesToRadians(Part.RollDegrees)) *
        FRotationMatrix::MakeFromXZ(X,TwinLatch::FrameUp(X,*P,*Q)).ToQuat();
    const FQuat Orient=(Target*Source.Inverse()).GetNormalized();
    Fit.Transform=FTransform(Orient,P->Position-Orient.RotateVector(Part.LocalA*Scale),Scale);
    if (Fit.Transform.ContainsNaN()) return Fail(ETLReason::BadInput);
    if (S+1.e-8 < Part.MinScale || S-1.e-8 > Part.MaxScale) return Fail(ETLReason::Length);
    if ((X|P->Out.GetSafeNormal())+1.e-8 < P->MinFacingCos ||
        ((-X)|Q->Out.GetSafeNormal())+1.e-8 < Q->MinFacingCos) return Fail(ETLReason::Direction);

    if (Part.bCheckClearance)
    {
        const double Half = 0.5*Fit.LengthCm-Part.EndInsetCm;
        if (!GetWorld() || Half <= 0.) return Fail(ETLReason::BadInput);
        FCollisionQueryParams Params(SCENE_QUERY_STAT(TwinLatchOverlap),false);
        Params.AddIgnoredActors(Ignore);
        const auto Box=FCollisionShape::MakeBox(FVector(Half,Part.HalfWidthCm,Part.HalfHeightCm));
        if (GetWorld()->OverlapBlockingTestByChannel(P->Position+0.5*D, Target,Part.Channel,Box,Params))
            return Fail(ETLReason::Obstructed);
    }
    Fit.Reason=ETLReason::Ok;
    return Fit;
}

FTLFit UTwinLatchComponent::Commit(int32 LinkId, const FTLFit& Proposal, const FTLPart& Part, const TArray<AActor*>& Ignore)
{
    FTLFit Fit;
    Fit.A=Proposal.A; Fit.B=Proposal.B; Fit.Revision=Revision;
    if (Proposal.Revision!=Revision){Fit.Reason=ETLReason::Outdated; return Fit;}
    if (LinkId < 0 || Occupied.Contains(LinkId)){Fit.Reason=ETLReason::BadId; return Fit;}
    if (!Proposal.IsValid()) return Fit;
    Fit=Preview(Proposal.A,Proposal.B,Part,Ignore);
    if (!Fit.IsValid()) return Fit;
    FTLLink Link;
    Link.Id=LinkId; Link.A=Fit.A; Link.B=Fit.B;
    Occupied.Add(LinkId,Link);
    ++Used.FindOrAdd(Fit.A);
    ++Used.FindOrAdd(Fit.B);
    Edges.Add(TwinLatch::Key(Fit.A,Fit.B));
    Fit.Revision=++Revision;
    return Fit;
}

bool UTwinLatchComponent::Release(int32 LinkId)
{
    FTLLink Link;
    if (!Occupied.RemoveAndCopyValue(LinkId,Link)) return false;
    --Used.FindChecked(Link.A);
    --Used.FindChecked(Link.B);
    Edges.Remove(TwinLatch::Key(Link.A,Link.B));
    ++Revision;
    return true;
}
