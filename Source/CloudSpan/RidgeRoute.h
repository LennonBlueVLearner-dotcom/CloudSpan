#pragma once
#include "CoreMinimal.h"
#include "SpanStressComponent.h"
#include "TwinLatchComponent.h"

namespace Ridge
{
using V=FVector;
using P=FVector2D;
constexpr int32 Stages=4;
constexpr double Bay=400., Axle=100., Speed=520., Approach=430., Station=10.;
constexpr int32 Row=20;
constexpr int32 Brace=0, Deck=1, Girder=2, Eraser=3;
inline int32 Key(int32 A,int32 B){return FMath::Min(A,B)*100+FMath::Max(A,B);}
inline V Down(){return V(0,0,-9.81);}

struct FPiece
{
    int32 A=-1, B=-1, Tool=Brace;
    FPiece()=default;
    FPiece(int32 I,int32 J,int32 T=Brace):A(FMath::Min(I,J)),B(FMath::Max(I,J)),Tool(T){}
    int32 Id() const {return Key(A,B);}
    bool operator==(const FPiece& S) const {return A==S.A && B==S.B && Tool==S.Tool;}
};
using FPlan=TArray<FPiece>;
struct FSurvey
{
    bool bReady=false, bConnected=false;
    int32 Gap=-1, FirstUnsafe=-1, PeakStep=0;
    double Peak=0., FirstAlpha=0.;
    int32 Critical=-1;
    FSpanReport Rest, Worst;
    TMap<int32,double> MaxById;
    bool Pass() const {return bReady && bConnected && FirstUnsafe<0;}
};

struct FRoute
{
    int32 Level=0, N=4, Budget=0;
    double Mass=0, Wind=0;
    FString Name;
    TArray<FSpanJoint> Joints;
    TArray<FTLAnchor> Sockets;
    FPlan Initial,Solution;

    void Init(int32 Stage);
    double Half() const {return N*Bay*.5;}
    int32 EndStep() const {return FMath::RoundToInt(2.*(Half()+Approach)/Station);}
    double XAt(int32 Step) const {return -Half()-Approach+Station*Step;}
    bool Has(int32 Id) const {return (Id>=0 && Id<=N) || (Id>=Row && Id<=Row+N);}
    int32 Index(int32 Id) const {return Id>=Row? Id-Row+N+1: Id;}
    V Pos(int32 Id) const {return Joints[Index(Id)].Position;}
    bool Fixed(int32 Id) const {return Joints[Index(Id)].bFixed;}
    int32 Price(const FPiece& Piece) const;
    int32 Cost(const FPlan& Plan) const;
    bool Allows(const FPiece& Piece) const;
    FTLPart Part(int32 Tool) const;
    FSpanMember Member(const FPiece& Piece) const;
    TArray<FTLLink> Links(const FPlan& Plan) const;
    bool Configure(USpanStressComponent* Stress,const FPlan& Plan) const;
    TArray<FSpanLoad> Loads(double X) const;
    FSurvey Survey(USpanStressComponent* Stress,const FPlan& Plan) const;
    static int32 Find(const FPlan& Plan,int32 Id);
};
}
