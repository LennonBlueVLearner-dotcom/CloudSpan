#pragma once
#include "RidgeRoute.h"
#include "ProceduralMeshComponent.h"

namespace Ridge
{
using C=FLinearColor;
constexpr double Circle=6.283185307179586;
inline V X(double D){return V(D,0,0);}
inline V Y(double D){return V(0,D,0);}
inline V Z(double D){return V(0,0,D);}
inline V Ring(double T,double R=1.){return V(FMath::Cos(T)*R,FMath::Sin(T)*R,0);}
inline double Sat(double T){return FMath::Clamp(T,0.,1.);}
inline double Smooth(double T){T=Sat(T);return T*T*(3.-2.*T);}
inline C Hue(uint32 RGB){return C::FromSRGBColor(FColor((RGB>>16)&255,(RGB>>8)&255,RGB&255));}
inline C Mix(C A,C B,double T){return FMath::Lerp(A,B,float(Sat(T)));}
inline C Mul(C A,double S){return A*float(S);}
inline C Heat(double U)
{
    if (U<.65) return Mix(Hue(0x1EA79E),Hue(0x96D86D),U/.65);
    if (U<.9) return Mix(Hue(0x96D86D),Hue(0xFFB52F),(U-.65)/.25);
    return Mix(Hue(0xFFB52F),Hue(0xF04432),(U-.9)/.10);
}

// All scenery is original geometry. Ground contacts, faceting and haze are vertex colours.
struct FArt
{
    TArray<V> Vertices;
    TArray<int32> Indices;
    TArray<FColor> Colors;
    int32 Theme=0;
    explicit FArt(int32 InTheme=0):Theme(InTheme){}
    C Shade(C Paint,V N) const
    {
        const double Light=N|V(-.501,.431,.75);
        const C Skylight(.013f,.026f,.043f);
        const float V0=float(.49+.16*N.Z+.49*FMath::Max(0.,Light));
        C K=Paint*V0+Skylight*float(FMath::Max(0.,.74-Light));
        if (Theme==3) K=K*C(1.16f,.89f,.81f)+C(.021f,.009f,.027f);
        if (Theme==2) K=K*C(.87f,.97f,1.09f)+C(.008f,.011f,.018f);
        return K;
    }
    void Point(V A,C Ink)
    {
        Vertices.Add(A);
        Colors.Add(Ink.ToFColor(false));
    }
    void Tri(V A,V B,V D,C Ca,C Cb,C Cd)
    {
        const int32 K=Vertices.Num();
        Point(A,Ca);Point(B,Cb);Point(D,Cd);
        Indices.Add(K);Indices.Add(K+1);Indices.Add(K+2);
    }
    void Tri(V A,V B,V D,C Ink){Tri(A,B,D,Ink,Ink,Ink);}
    void Quad(V A,V B,V D,V E,C Ca,C Cb,C Cd,C Ce)
    {
        const int32 K=Vertices.Num();
        Point(A,Ca);Point(B,Cb);Point(D,Cd);Point(E,Ce);
        Indices.Add(K);Indices.Add(K+1);Indices.Add(K+2);
        Indices.Add(K);Indices.Add(K+2);Indices.Add(K+3);
    }
    void Quad(V A,V B,V D,V E,C Ink){Quad(A,B,D,E,Ink,Ink,Ink,Ink);}
    void Face(V O,V U,V W,C Ink){Quad(O-U-W,O+U-W,O+U+W,O-U+W,Ink);}
    void Prism(V O,V I,V J,V K,C Paint)
    {
        for (double Sign:{-1.,1.})
        {
            Face(O+I*Sign,J,K,Shade(Paint,I.GetSafeNormal()*Sign));
            Face(O+J*Sign,I,K,Shade(Paint,J.GetSafeNormal()*Sign));
            Face(O+K*Sign,I,J,Shade(Paint,K.GetSafeNormal()*Sign));
        }
    }
    // Dimensions are full sizes.
    void Box(V O,V Size,C Paint){Prism(O,X(.5*Size.X),Y(.5*Size.Y),Z(.5*Size.Z),Paint);}
    void Beam(V A,V B,double W,double H,C Paint,V Up=V::UpVector)
    {
        const V I=(B-A).GetSafeNormal();
        if (FMath::Abs(I|Up)>.999) Up=V::RightVector;
        const V J=(Up^I).GetSafeNormal();
        Prism((A+B)*.5,(B-A)*.5,J*(W*.5),(I^J)*(H*.5),Paint);
    }
    void Rod(V A,V B,double Bottom,double Top,C Ink,int32 Sides=8,bool Caps=true,double Phase=0)
    {
        const V D=B-A,I=D.GetSafeNormal();
        const V U=FMath::Abs(I.Z)>.99 ? V::ForwardVector : (I^V::UpVector).GetSafeNormal();
        const V W=(I^U).GetSafeNormal();
        V Prev=U*FMath::Cos(Phase)+W*FMath::Sin(Phase);
        for (int32 K=1;K<=Sides;++K)
        {
            const double T=Phase+Circle*K/Sides;
            const V Next=U*FMath::Cos(T)+W*FMath::Sin(T);
            const V P0=A+Prev*Bottom,P1=A+Next*Bottom,Q1=B+Next*Top,Q0=B+Prev*Top;
            const V N=((P1-P0)^(Q0-P0)).GetSafeNormal();
            const C Light=Shade(Ink,N);
            if (Top<.1) Tri(P0,P1,B,Mul(Light,.80),Mul(Light,.80),Mul(Light,1.25));
            else Quad(P0,P1,Q1,Q0,Light);
            if (Caps && Bottom>.1) Tri(A,P0,P1,Shade(Ink,-I));
            if (Caps && Top>.1) Tri(B,Q0,Q1,Shade(Ink,I));
            Prev=Next;
        }
    }
    void Rod(V A,V B,double R,C Ink,int32 Sides=8){Rod(A,B,R,R,Ink,Sides);}
    void Disc(V O,double Rx,double Ry,C Ink,int32 Sides=12)
    {
        for (int32 I=0;I<Sides;++I) Tri(O,O+Ring(Circle*I/Sides)*V(Rx,Ry,1),O+Ring(Circle*(I+1)/Sides)*V(Rx,Ry,1),Ink);
    }
    void Gem(V O,V Radius,C Paint,int32 Sides=7,double Yaw=0)
    {
        for (int32 I=0;I<Sides;++I)
        {
            const double T=Circle*I/Sides+Yaw,U=T+Circle/Sides;
            const V A=O+(Ring(T,.84)-Z(.44))*Radius,B=O+(Ring(U,.84)-Z(.44))*Radius;
            const V D=O+(Ring(U+.36,.88)+Z(.41))*Radius,E=O+(Ring(T+.36,.88)+Z(.41))*Radius;
            const V H=O+Z(Radius.Z),L=O-Z(Radius.Z);
            auto Facet=[&](V P0,V P1,V P2){Tri(P0,P1,P2,Shade(Paint,((P1-P0)^(P2-P0)).GetSafeNormal()));};
            Facet(A,B,D);Facet(A,D,E);Facet(E,D,H);Facet(B,A,L);
        }
    }
    void Submit(UProceduralMeshComponent* Target,int32 Section=0)
    {
        if (!Target) return;
        if (Vertices.IsEmpty()){Target->ClearMeshSection(Section);return;}
        Target->CreateMeshSection(Section,Vertices,Indices,{}, {},Colors,{},false);
    }
};

void Landscape(FArt& Art,FArt& Sky,const FRoute& Map);
void Weather(FArt& Art,const FRoute& Map,double Time);
void Van(FArt& Art,V Centre,double Pitch,double Roll,double Yaw,double Drive,double Time,bool bNight);
void MemberArt(FArt& Art,V A,V B,int32 Kind,C Paint,bool bHeat,bool bGhost=false);
void Bolts(FArt& Art,V O,bool bFixed,bool bUpper);
}
