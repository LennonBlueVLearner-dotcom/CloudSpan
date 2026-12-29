#include "RidgeArt.h"

namespace Ridge
{
namespace
{
struct FPalette
{
    C Sky=Hue(0x5FBEDD), Horizon=Hue(0xF4E6C8), Mist=Hue(0xA7CFD8);
    C Field=Hue(0x99C957), Cliff=Hue(0x776C66), Dark=Hue(0x1E6863);
    C Water=Hue(0x087B93),Leaf=Hue(0x40905A), Sun=Hue(0xF4CA4F),Snow=Hue(0xF6FAEE);
    explicit FPalette(int32 Level)
    {
        if (Level==1)
        {
            Field=Hue(0xE1BB55);Leaf=Hue(0xD07829);Dark=Hue(0x625D3D);Cliff=Hue(0xA97F6A);
            Water=Hue(0x478DAD);Horizon=Hue(0xFFE1B4);
        }
        if (Level==2)
        {
            Field=Hue(0xD5E9E1);Leaf=Hue(0x6EAEAB);Dark=Hue(0x325967);Cliff=Hue(0x788294);
            Sky=Hue(0x568EC3);Water=Hue(0x48829E);Horizon=Hue(0xEDF1F5);
            Mist=Hue(0xABC7E5);
        }
        if (Level==3)
        {
            Field=Hue(0xCE8B45);Leaf=Hue(0xBA4A28);Dark=Hue(0x47415A);Cliff=Hue(0x8F6268);
            Sky=Hue(0xD46D8E);Horizon=Hue(0xFFD08B);Water=Hue(0x77669C);Snow=Hue(0xFFD498);
            Mist=Hue(0xD68A89);
        }
    }
};
void Peak(FArt& A,const FPalette& P0,FRandomStream& Gen,V O,double Radius,double H,double Fog,bool bSnow)
{
    constexpr int Sides=11;
    V Foot[Sides],Middle[Sides],Cap[Sides];
    const V Top=O+V(Radius*Gen.FRandRange(-.32f,.36f),0,H);
    for (int I=0;I<Sides;++I)
    {
        const V Dir=Ring(Circle*I/Sides,Radius*Gen.FRandRange(.83f,1.19f))*V(1.,.73,1.);
        Foot[I]=O+Dir;
        const double L=Gen.FRandRange(.21f,.5f);
        Middle[I]=FMath::Lerp(Foot[I],Top,L)+Dir*Gen.FRandRange(.015f,.15f);
        Cap[I]=FMath::Lerp(Middle[I],Top,Gen.FRandRange(.42f,.74f));
    }
    const C Stone=Mix(P0.Dark,Hue(0x58738E),bSnow?.84:.34);
    auto Paint=[&](V U,V W,V Q,bool Frost)
    {
        const V N=((W-U)^(Q-U)).GetSafeNormal();
        const C K=A.Shade(Frost?P0.Snow:Stone,N);
        auto Atmosphere=[&](V Point)
        {
            double F=Fog+.21*Sat((Top.Z-Point.Z)/H);
            if (Frost) F*=.51;
            return Mix(K,P0.Mist,F);
        };
        A.Tri(U,W,Q,Atmosphere(U),Atmosphere(W),Atmosphere(Q));
    };
    for (int I=0;I<Sides;++I)
    {
        const int J=(I+1)%Sides;
        Paint(Foot[I],Foot[J],Middle[J],false);
        Paint(Foot[I],Middle[J],Middle[I],false);
        Paint(Middle[I],Middle[J],Cap[I],false);
        Paint(Cap[I],Middle[J],Cap[J],false);
        Paint(Cap[I],Cap[J],Top,bSnow);
    }
}
void Background(FArt& A,const FPalette& P0,FRandomStream& G)
{
    // Sky wall and three staggered ranges. No textures or outside assets.
    for (int I=0;I<36;++I)
    {
        V F=Ring(Circle*I/36.,62000),D=Ring(Circle*(I+1)/36.,62000);
        A.Quad(F-Z(26000),D-Z(26000),D+Z(80),F+Z(80),P0.Mist,P0.Mist,P0.Horizon,P0.Horizon);
        A.Quad(F+Z(80),D+Z(80),D+Z(6350),F+Z(6350),P0.Horizon,P0.Horizon,P0.Sky,P0.Sky);
        A.Quad(F+Z(6350),D+Z(6350),D+Z(65000),F+Z(65000),P0.Sky);
    }
    for (int I=-10;I<=10;++I)
    {
        const double K=I*.134;
        V O(FMath::Sin(K),-FMath::Cos(K),0);
        Peak(A,P0,G,O*G.FRandRange(23500,26000)-Z(3700),G.FRandRange(4400,8700),G.FRandRange(4860,6720),.54,true);
        Peak(A,P0,G,O*G.FRandRange(13400,15400)-Z(2500),G.FRandRange(3200,5700),G.FRandRange(3210,4390),.34,true);
        Peak(A,P0,G,O*G.FRandRange(7900,9100)-Z(2100),G.FRandRange(2300,3400),G.FRandRange(2090,2810),.30,false);
    }
    for (int I=0;I<15;++I)
    {
        const V O(G.FRandRange(-21000,21000),G.FRandRange(-18100,-12500),G.FRandRange(1120,2290));
        const C Paint=Mix(P0.Horizon,Hue(0xFFFFFF),.47);
        for (int J=0;J<5;++J)
        {
            const double R=G.FRandRange(140,460);
            A.Gem(O+X(J*620)+Z(R*.42),V(R*2.8,R,R),Paint,7,G.FRand());
        }
    }
}

void Pine(FArt& A,V O,double H,C Dark,C Light,double Phase,bool Snow=false)
{
    A.Rod(O,O+Z(H*.78),H*.041,H*.018,Hue(0x69433C),5,false);
    for (int J=0;J<3;++J)
    {
        const double R=H*(.231-.044*J);
        const V B=O+Z(H*(.16+.205*J)),D=O+Z(H*(.64+.18*J));
        A.Rod(B,D,R,0.,Mix(Dark,Light,.20+J*.24),7,false,Phase+J*.38);
        if (Snow) A.Rod(FMath::Lerp(B,D,.28),D+Z(2.),R*.78,0.,Hue(0xE7F5EF),7,false,Phase+J*.38);
    }
}
void Tree(FArt& A,V O,double H,C Leaf,double Phase)
{
    A.Rod(O,O+Z(H*.82),H*.04,H*.021,Hue(0x72402C),6);
    for (int I=0;I<4;++I)
    {
        const V D=Ring(Phase+2.1*I,H*.17);
        const V B=O+D+Z(H*(.49+.098*I));
        A.Rod(O+Z(.25*H),B,H*.022,H*.010,Hue(0x77533D),5);
        A.Gem(B,V(.23,.21,.31)*H,Mul(Leaf,.78+.13*I),7,Phase+I);
    }
}
void Meadow(FArt& A,FRandomStream& G,const FPalette& P0,V O,double W,double D,int Count)
{
    for (int I=0;I<Count;++I)
    {
        const V Pt=O+V(G.FRandRange(-W,W),G.FRandRange(-D,D),.4);
        if (I%6==0)
        {
            const double R=G.FRandRange(8,39);
            A.Gem(Pt,V(1.4,1,.72)*R,Mix(P0.Cliff,P0.Field,.27),5,G.FRand()*Circle);
        }
        else if (I%5==0)
        {
            const double R=G.FRandRange(4,10);
            A.Tri(Pt-X(2),Pt+X(2),Pt+Z(R*2.8),P0.Dark);
            A.Gem(Pt+Z(R*2.8),V(1,1,.64)*R,I%2?P0.Sun:P0.Snow,4,G.FRand()*Circle);
        }
        else
        {
            for (int J=0;J<3;++J)
            {
                const V D0=Ring(2.*J+G.FRandRange(0,1),G.FRandRange(4,16));
                A.Tri(Pt-D0*.46,Pt+D0*.46,Pt+D0+Z(G.FRandRange(10,29)),P0.Leaf,P0.Leaf,P0.Field);
            }
        }
    }
}

void Bluff(FArt& A,const FPalette& P0,FRandomStream& G,V O,double Rx,double Ry,double H,C Rock,C Top,int Sides=9)
{
    V R0[24], R1[24],R2[24];
    const double Phase=G.FRand()*.8;
    for (int I=0;I<Sides;++I)
    {
        V D=Ring(Circle*I/Sides+Phase)*V(Rx,Ry,0)*G.FRandRange(.86f,1.13f);
        R0[I]=O+D;
        R1[I]=O+D*G.FRandRange(.92f,1.07f)-Z(G.FRandRange(.055f,.15f)*H);
        R2[I]=O+D*G.FRandRange(.85f,1.24f)-Z(H);
    }
    for (int I=0;I<Sides;++I)
    {
        int J=(I+1)%Sides;
        const V N=((R2[I]-R0[I])^(R0[J]-R0[I])).GetSafeNormal();
        const C S=Mul(A.Shade(Rock,N),G.FRandRange(.8f,1.14f));
        const C Shadow=Mix(Mul(S,.5),P0.Water,.22);
        const C Crest=Mix(S,Top,.35);
        A.Quad(R0[I],R0[J],R1[J],R1[I],Crest,Crest,S,S);
        A.Tri(R1[I],R1[J],R2[J],S,S,Shadow);
        A.Tri(R1[I],R2[J],R2[I],Mul(S,.84),Shadow,Shadow);
        A.Tri(O,R0[I],R0[J],Top,Mul(Top,.94),Mul(Top,.94));
    }
}

void Gorge(FArt& A,const FRoute& Map,const FPalette& P0,FRandomStream& G)
{
    const double H=Map.Half();
    // Water is intentionally flat. Moving highlights and two falls give the canyon scale.
    const C Near=Mix(P0.Water,P0.Dark,.2),Far=Mix(P0.Water,P0.Mist,.26);
    A.Quad(V(-20000,-11000,-1260),V(20000,-11000,-1260),V(20000,8200,-1260),V(-20000,8200,-1260),Far,Far,Near,Near);
    for (int Side:{-1,1})
    {
        for (int I=0;I<14;++I)
        {
            const double X0=Side*(H+G.FRandRange(-200,1600));
            const double Y0=G.FRandRange(-5900,-3100);
            const double Z0=G.FRandRange(-630,170);
            V O(X0,Y0,Z0);
            Bluff(A,P0,G,O,780,730,1700,Mix(P0.Cliff,P0.Mist,.46),Mix(P0.Field,P0.Mist,.41));
            for (int J=0;J<9;++J)
            {
                const V B=O+Ring(G.FRand()*Circle,G.FRandRange(140,600));
                Pine(A,B,G.FRandRange(120,395),Mix(P0.Dark,P0.Mist,.36),Mix(P0.Leaf,P0.Mist,.44),G.FRand(),Map.Level==2);
            }
        }
        for (int I=0;I<14;++I)
        {
            const double X0=Side*(H+G.FRandRange(-140,490));
            const double Y0=G.FRandRange(-3100,-1160);
            const double Z0=G.FRandRange(-870,-415);
            V O(X0,Y0,Z0);
            Bluff(A,P0,G,O,420,680,1280,Mix(P0.Cliff,P0.Mist,.23),Mix(P0.Field,P0.Mist,.23));
            for (int J=0;J<4;++J)
                Pine(A,O+V(G.FRandRange(-240,240),G.FRandRange(-260,260),0),G.FRandRange(165,395),
                    Mix(P0.Dark,P0.Mist,.16),Mix(P0.Leaf,P0.Mist,.2),G.FRand(),Map.Level==2);
        }
        for (int I=0;I<52;++I)
        {
            const V O(Side*(H+G.FRandRange(-620,620)),G.FRandRange(-3280,2200),-1250);
            const double R=G.FRandRange(24,180);
            A.Disc(O,1.4*R,1.26*R,Mix(P0.Water,P0.Snow,.61));
            A.Gem(O,V(1.24,1,.7)*R,Mix(P0.Cliff,P0.Water,.25),6,G.FRand());
        }
    }
    for (int I=0;I<72;++I)
    {
        const V O(G.FRandRange(-H,H),G.FRandRange(-4100,1800),-1255);
        A.Disc(O,G.FRandRange(15,115),G.FRandRange(8,47),Mul(P0.Water,G.FRandRange(.89f,1.25f)),6);
    }
    const double F=-H*.72;
    Bluff(A,P0,G,V(F,-2630,-158),485,360,1260,Mix(P0.Cliff,P0.Mist,.26),Mix(P0.Field,P0.Mist,.21));
    for (int I=0;I<10;++I)
    {
        const double W=G.FRandRange(10,32),XL=F-123+I*25;
        const C Mist=Mix(P0.Snow,P0.Water,G.FRandRange(.1f,.42f));
        const V B(XL,-2620,-154+I*.21);
        const V Lip(XL,-2200+G.FRandRange(4,28),B.Z);
        V Toe(XL+G.FRandRange(-34,34),-2020+G.FRandRange(0,54),-1252);
        A.Quad(B-X(W),B+X(W),Lip+X(W),Lip-X(W),Mist);
        A.Quad(Lip-X(W),Lip+X(W),Toe+X(W*1.3),Toe-X(W*1.3),Mist,Mist,P0.Snow,P0.Snow);
        A.Gem(Toe,V(87,90,75)*G.FRandRange(.5f,1.32f),Mix(P0.Snow,P0.Water,.2),6,G.FRand());
    }
}
void Cabin(FArt& A,V O,double Scale,bool Snow)
{
    const C Roof=Hue(0xBD4631), Timber=Hue(0x6B4031), Plaster=Hue(0xFFD89A),Lip=Hue(0x4E3530);
    auto B=[&](V Pt,V Size,C Ink){A.Box(O+Pt*Scale,Size*Scale,Ink);};
    auto Beam=[&](V P0,V P1,double W,double H,C Ink){A.Beam(O+P0*Scale,O+P1*Scale,W*Scale,H*Scale,Ink);};
    B(V(0,0,12),V(423,376,24),Hue(0x6F645C));
    B(Z(120),V(390,354,206),Plaster);
    for (int S:{-1,1})
    {
        const V W=Y(S*177);
        A.Tri(O+(W+V(-195,0,223))*Scale,O+(W+V(195,0,223))*Scale,O+(W+Z(354))*Scale,Plaster);
        Beam(V(S*234,0,200),Z(356),436,24,Snow?Hue(0xF1ECE1):Roof);
        for (int J=-4;J<=4;++J) Beam(V(S*234,49*J,214),V(0,49*J,369),5,5,Snow?Hue(0xD1E4EB):Hue(0xCD5730));
        for (int J:{-1,1})
        {
            B(V(S*190,J*175,120),V(20,20,225),Timber);
            Beam(V(S*238,J*218,197),V(0,J*218,358),17,20,Lip);
        }
        B(V(0,S*182,218),V(390,13,18),Timber);
        B(V(S*112,183,116),V(84,16,92),Lip);
        B(V(S*112,193,116),V(64,10,71),Hue(0xFFBF48));
        B(V(S*112,202,116),V(8,8,76),Timber);
        B(V(S*112,202,116),V(76,8,8),Timber);
        B(V(S*112,202,66),V(104,28,17),Timber);
        B(V(S*198,22,120),V(14,102,90),Timber);
        B(V(S*210,22,120),V(10,85,74),Hue(0x4E8992));
        B(V(S*217,22,120),V(7,8,80),Timber);
    }
    B(V(0,190,86),V(79,21,142),Timber);
    B(V(0,204,88),V(59,11,124),Hue(0xA45532));
    B(V(0,207,122),V(35,9,38),Hue(0xFFCA55));
    B(V(0,186,271),V(56,12,46),Lip);
    B(V(0,196,271),V(36,8,26),Hue(0x8ABCBC));
    B(V(-114,-65,302),V(59,59,208),Hue(0x814A39));
    B(V(-114,-65,406),V(72,72,17),Timber);
    B(V(0,238,15),V(125,78,31),Hue(0xA87B54));
}
V MillBase(const FRoute& Map){return V(Map.Half()+692,-820,0);}
void Mill(FArt& A,const FRoute& Map)
{
    const V O=MillBase(Map);
    const C Yellow=Hue(0xF5E3BF), Red=Hue(0xC2462A), Brown=Hue(0x774333);
    A.Rod(O,O+Z(475),158,95,Yellow,12);
    A.Rod(O+Z(440),O+Z(595),148,13,Red,12);
    A.Rod(O+Z(588),O+Z(634),9,Brown);
    A.Rod(O+Z(96),O+Z(142),150,144,Red,12);
    A.Rod(O+Z(334),O+Z(360),159,159,Brown,12);
    for (int I=0;I<12;++I)
    {
        V D=Ring(Circle*I/12.,151),E=Ring(Circle*(I+1)/12.,151);
        A.Rod(O+D+Z(352),O+D+Z(412),5,Brown,5);
        A.Rod(O+D+Z(410),O+E+Z(410),5,Brown,5);
    }
    A.Box(O+V(0,148,61),V(64,32,122),Brown);
    A.Box(O+V(0,128,238),V(49,25,69),Hue(0x234256));
    A.Box(O+V(0,142,238),V(28,9,48),Hue(0xFFC057));
    A.Rod(O+Z(439),O+Z(439)+Y(218),36,32,Brown,10);
}
void Bank(FArt& A,const FPalette& Pal,FRandomStream& G,const FRoute& Map,int Side)
{
    const double H=Map.Half(), S=Side;
    auto At=[&](double X0,double Y0,double Z0){return V(S*(H+X0),Y0,Z0);};
    const C Grass=Pal.Field, Shadow=Mix(Pal.Dark,Grass,.19);
    // The cap has a clear rectangular bridge abutment and irregular edges away from the road.
    const double Footprint[]={-2500,-1810,-1400,-1040,-790,-540,-324,-175,175,342,560,784,987,1280,1590,1920};
    V Last=V::ZeroVector,Foot=V::ZeroVector;
    for (int I=0;I<16;++I)
    {
        const double T=Footprint[I];
        const double Recess=FMath::Abs(T)<=175?0.:G.FRandRange(165,313)+FMath::Max(0.,FMath::Abs(T)-760.)*(T>0?.71:.52);
        const V Edge=At(Recess,T,-3);
        const V Bottom=At(Recess-G.FRandRange(0,60),T,-1410);
        if (I>0)
        {
            const double U=Footprint[I-1];
            const C Top=Mul(Grass,G.FRandRange(.96f,1.05f));
            A.Quad(Last,Edge,At(4900,T,-3),At(4900,U,-3),Top);
            A.Quad(Last,Edge,Edge-Z(25),Last-Z(25),Mul(Grass,.63));
            A.Quad(Last-Z(25),Edge-Z(25),Bottom,Foot,Mul(Pal.Cliff,.75),Pal.Cliff,Mul(Pal.Cliff,.34),Mul(Pal.Cliff,.36));
            if (FMath::Abs(T)>180 && (T<0. || T>540.))
            {
                for (int K=0;K<3;++K)
                {
                    const double Depth=G.FRandRange(70,680);
                    const V O=FMath::Lerp(Last,Edge,(K+.5)/3.)-Z(Depth)+X(S*42);
                    const double R=G.FRandRange(98,222);
                    const C DarkRock=Mul(Pal.Cliff,G.FRandRange(.61f,.97f));
                    Bluff(A,Pal,G,O,R,R*1.15,1360,DarkRock,Mix(DarkRock,Grass,G.FRandRange(.24f,.66f)),6);
                    if (K==1 && T<-625)
                        Pine(A,O,G.FRandRange(125,283),Pal.Dark,Pal.Leaf,G.FRand(),Map.Level==2);
                }
            }
        }
        Last=Edge;Foot=Bottom;
    }
    const C Road=Hue(0xB99669),Stone=Hue(0x8C8174), Dark=Hue(0x51434B), EdgeWood=Hue(0x99613D);
    A.Box(At(1870,0,-8),V(3740,348,16),Mul(Road,.68));
    A.Box(At(1870,0,-3),V(3740,314,9),Road);
    for (int J:{-1,1})
    {
        A.Box(At(1620,J*82,1.8),V(3240,31,.5),Mul(Road,.85));
        for (int I=0;I<12;++I)
        {
            V Base=At(146+I*146,J*175,0);
            A.Box(Base+Z(36),V(17,17,88),EdgeWood);
            A.Box(Base+Z(79),V(22,22,8),Hue(0xEDBC75));
            if (I<11) for (int K:{27,54})
                A.Beam(Base+Z(K),Base+Z(K)+X(S*146),11,13,Hue(0xD09B5D));
        }
    }
    for (int I=0;I<78;++I)
    {
        A.Disc(At(G.FRandRange(40,1600),G.FRandRange(-144,144),2.2),G.FRandRange(2,11),4,
            Mul(Road,G.FRandRange(.6f,1.4f)),6);
    }
    // Masonry pilaster, ochre side plates and an exposed lower bolt.
    const int K0=Side<0?0:Map.N;
    const V Low=Map.Pos(Row+K0);
    A.Box(At(68,0,-306),V(105,290,600),Mul(Stone,.74));
    for (int I=0;I<9;++I)
    {
        A.Box(At(62,0,-50-I*65),V(117,320,62),Mul(Stone,G.FRandRange(.76f,1.21f)));
        for (int J:{-1,1})
            A.Box(At(2,J*108,-50-I*65),V(9,87,50),Mul(Stone,G.FRandRange(.84f,1.16f)));
    }
    A.Box(At(47,0,-16),V(160,452,32),Hue(0xCDB18B));
    A.Box(Low+X(S*1),V(158,240,176),Dark);
    A.Box(Low-X(S*12),V(152,260,126),Hue(0xD67627));
    for (int I=0;I<3;++I) A.Box(Low-X(S*48)+Z((I-1)*35),V(99,267,12),Hue(0x543C34));
    for (int J:{-1,1})
    {
        A.Box(At(4,J*189,57),V(54,52,119),Hue(0x584544));
        A.Box(At(4,J*189,90),V(62,58,22),Hue(0xFFB642));
        A.Box(At(4,J*189,124),V(48,48,18),Hue(0xFFF4B8));
        A.Box(At(4,J*189,138),V(62,62,12),Dark);
    }
    for (int I=0;I<90;++I)
    {
        const double X0=G.FRandRange(285,3000),Y0=G.FRandRange(-2100,-348);
        if (X0<355+FMath::Max(0.,-850.-Y0)*.65) continue;
        if (Side>0 && FMath::Abs(X0-692)<338 && FMath::Abs(Y0+820)<610) continue;
        if (Side<0 && FMath::Abs(X0-673)<422 && FMath::Abs(Y0+525)<513) continue;
        const V O=At(X0,Y0,-2);
        const double TreeH=G.FRandRange(210,607);
        A.Disc(O+V(TreeH*.18,-.17*TreeH,.35),.32*TreeH,.22*TreeH,Shadow,8);
        if (I%4==1 && Map.Level!=2) Tree(A,O,TreeH*.83,I%3==0?Pal.Sun:Pal.Leaf,G.FRand()*5.);
        else Pine(A,O,TreeH,Mul(Pal.Dark,G.FRandRange(.76f,1.23f)),Pal.Leaf,G.FRand(),Map.Level==2);
    }
    for (int I=0;I<36;++I)
    {
        double X0=G.FRandRange(360,2270), Y0=G.FRandRange(552,1462);
        if (X0<386+FMath::Max(0.,Y0-704.)*.8) continue;
        const V O=At(X0,Y0,-2.4);
        const double TreeH=G.FRandRange(167,345);
        A.Disc(O+X(51),110,86,Shadow);
        if (I%3!=0) Pine(A,O,TreeH,Pal.Dark,Pal.Leaf,G.FRand(),Map.Level==2);
        else Tree(A,O,TreeH*.84,I%2?Pal.Leaf:Pal.Sun,G.FRand()*5.);
    }
    Meadow(A,G,Pal,At(975,447,-2),691,244,168);
    Meadow(A,G,Pal,At(895,-434,-2),599,210,132);
    if (Side<0)
    {
        const V O=At(673,-574,0);
        A.Disc(O+V(86,-23,-1),432,310,Shadow);
        Cabin(A,O,1.18,Map.Level==2);
        Cabin(A,At(1349,-425,0),.78,Map.Level==2);
        // Postal collection box with a white envelope symbol.
        const V B=At(218,-233,0);
        A.Box(B+Z(47),V(14,16,106),Dark);
        A.Box(B+Z(91),V(76,49,57),Hue(0xC6422C));
        A.Rod(B+Z(119)-X(38),B+Z(119)+X(38),24,Hue(0xE45531),9);
        A.Box(B+V(0,26,101),V(38,5,8),Dark);
    }
    else
    {
        A.Disc(MillBase(Map)+V(90,-40,-1),311,185,Shadow);
        Mill(A,Map);
        Cabin(A,At(1250,-530,0),1.11,Map.Level==2);
        const V Post=At(302,-220,0);
        A.Rod(Post,Post+Z(360),7,Hue(0x52413E));
        A.Gem(Post+Z(363),V(14),Pal.Sun);
        A.Box(Post+Z(103),V(110,16,63),Hue(0x197B6B));
        for (int J:{-1,1}) A.Beam(Post+V(-11,12,103+J*18),Post+V(16,12,103),7,8,Pal.Snow);
    }
}

void Balloon(FArt& A,V O,double Size)
{
    constexpr int Sectors=16;
    const double R[]={.15,.52,.86,1.,.90,.60,.19};
    const double H[]={0,.46,.94,1.48,1.94,2.24,2.38};
    for (int I=0;I<Sectors;++I)
    {
        const double T=I*Circle/Sectors,U=(I+1)*Circle/Sectors;
        V D0=Ring(T,Size),D1=Ring(U,Size);
        for (int K=0;K<6;++K)
        {
            const V B=O+D0*R[K]+Z(Size*H[K]),D=O+D1*R[K]+Z(Size*H[K]);
            const V E=O+D1*R[K+1]+Z(Size*H[K+1]),F=O+D0*R[K+1]+Z(Size*H[K+1]);
            const C Paint=K==0?Hue(0xB1452F):(I/2)%2?Hue(0xFDE5A2):Hue(0xEE562E);
            A.Quad(B,D,E,F,A.Shade(Paint,((D-B)^(F-B)).GetSafeNormal()));
        }
        if (!(I%4)) A.Rod(O+D0*.14,O-Z(Size*.4)+D0*.13,Size*.009,Hue(0x78442D),4);
    }
    A.Box(O-Z(Size*.46),V(.32,.32,.23)*Size,Hue(0x8E522B));
    A.Box(O-Z(Size*.36),V(.37,.37,.037)*Size,Hue(0xE7BA63));
}
} // namespace

void Landscape(FArt& A,FArt& Sky,const FRoute& Map)
{
    FPalette Pal(Map.Level);
    FRandomStream G(2507+Map.Level*107);
    Background(Sky,Pal,G);
    Gorge(A,Map,Pal,G);
    Bank(A,Pal,G,Map,-1);
    Bank(A,Pal,G,Map,1);
}
void Weather(FArt& A,const FRoute& Map,double Time)
{
    const FPalette Pal(Map.Level);
    V Hub=MillBase(Map)+V(0,213,439);
    for (int I=0;I<4;++I)
    {
        const double T=Time*(.39+Map.Wind*2.5)+I*Circle/4.+.45;
        const V D(FMath::Cos(T),0,FMath::Sin(T)),N(-D.Z,0,D.X);
        const C Canvas=Hue(0xFFE9BB),Wood=Hue(0x6E3E2C);
        A.Beam(Hub,Hub+D*362,13,13,Wood,V::RightVector);
        const V B=Hub+Y(2);
        A.Quad(B+D*95,B+D*347,B+D*347+N*68,B+D*95+N*52,Canvas);
        for (int J=0;J<6;++J)
        {
            V O=B+Y(4)+D*(96+49*J);
            A.Beam(O,O+N*(54+3.2*J),5,6,Wood,V::RightVector);
        }
    }
    A.Rod(Hub-Y(15),Hub+Y(28),29,Hue(0xD47835),12);
    A.Rod(Hub+Y(28),Hub+Y(40),14,Hue(0x493849),10);
    V Base(Map.Half()+302,-220,346);
    for (int I=0;I<12;++I)
    {
        auto Flag=[&](double U){return Base+V(175*U,U*34*FMath::Sin(10*U-5*Time),-U*(21+8*FMath::Cos(6*U-4*Time)));};
        double T=I/12.,U=(I+1)/12.;
        A.Quad(Flag(T),Flag(U),Flag(U)-Z(86.-U*40),Flag(T)-Z(86.-T*40),I%4==0?Pal.Snow:Hue(0xF56627));
    }
    Balloon(A,V(-490+570*FMath::Sin(Time*.038),-7300,296+66*FMath::Cos(Time*.22)),Map.Level==2?173:256);
    const C Wing=Mix(Pal.Dark,Hue(0x536A80),.44);
    for (int I=0;I<6;++I)
    {
        const double P0=.092*Time+I*.105;
        const V O(2480*FMath::Sin(P0),-2950+830*FMath::Cos(P0),446+58*FMath::Sin(8.*P0)+I*25.);
        const double Flap=FMath::Sin(.87*I+5.*Time);
        for (int J:{-1,1})
        {
            V D=V(J*57,-23,16+14*Flap);
            A.Tri(O,O+D,O+D*.42+Z(10),Wing);
            A.Tri(O+D,O+D*.42+Z(10),O+D+V(J*34,-15,Flap*32-13),Wing);
        }
    }
    FRandomStream G(5104);
    for (int I=0;I<145;++I)
    {
        const double T=G.FRand()+Time*G.FRandRange(.12f,.52f);
        const V B(G.FRandRange(-Map.Half(),Map.Half()),G.FRandRange(-4100,1200)+250*FMath::Frac(T),-1248);
        const double U=FMath::Sin(PI*FMath::Frac(T));
        A.Face(B,X(G.FRandRange(20,80)*U),Y(6*U),Mix(Pal.Water,Pal.Snow,U*.75));
    }
    for (int I=0;I<23;++I)
    {
        const double T=FMath::Frac(G.FRand()+Time*.71);
        const V B(-Map.Half()*.72+G.FRandRange(-122,116),-2164+248*T,-165-T*1087);
        A.Beam(B,B+V(0,24,-124),G.FRandRange(4,13),5,Pal.Snow);
    }
}
} // namespace Ridge
