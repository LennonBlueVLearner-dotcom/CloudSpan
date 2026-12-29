#include "RidgeArt.h"

namespace Ridge
{
void Bolts(FArt& A,V O,bool Fixed,bool Upper)
{
    const C Iron=Hue(0x293E48),Trim=Fixed?Hue(0xF9B43E):Hue(0xB9C8BF);
    const double W=Upper?163.:139.;
    A.Beam(O-Y(W),O+Y(W),35,32,Iron);
    for (int S:{-1,1})
    {
        A.Rod(O+Y(S*(W-20)),O+Y(S*(W+7)),29,Trim,8);
        A.Rod(O+Y(S*(W+7)),O+Y(S*(W+13)),17,Iron,10);
        A.Rod(O+Y(S*(W+13)),O+Y(S*(W+19)),10,Trim,6);
    }
}
void MemberArt(FArt& A,V U,V W,int32 Kind,C Paint,bool Stress,bool Ghost)
{
    V I=(W-U).GetSafeNormal();
    // A logical section is rendered as a cross-braced pair, not two independent load paths.
    V J=V::RightVector;
    V K=(I^J).GetSafeNormal();
    if (K.IsNearlyZero()) K=V::UpVector;
    const C Iron=Hue(0x293C47),Side=Hue(0x425661),Bronze=Hue(0xE98A30);
    if (Kind==Brace)
    {
        const C Steel=Stress || Ghost?Paint:Hue(0x31858B);
        for (int S:{-1,1})
        {
            V P0=U+J*(S*125.),P1=W+J*(S*125.);
            A.Beam(P0,P1,19,23,Mul(Steel,.86),K);
            for (int H:{-1,1})
                A.Beam(P0+K*(H*13),P1+K*(H*13),28,5,Steel,K);
            if (!Ghost)
            {
                for (int H:{0,1})
                {
                    const V B=H?P1:P0;
                    const V D=I*(H?-1.:1.);
                    A.Beam(B+D*18,B+D*52,32,35,Iron,K);
                    A.Beam(B+D*49,B+D*58,33,36,Bronze,K);
                }
                for (double T:{.29,.71})
                {
                    const V B=FMath::Lerp(P0,P1,T);
                    A.Beam(B-I*3,B+I*3,29,34,Side,K);
                }
            }
        }
        if (!Ghost)
        {
            A.Beam(FMath::Lerp(U,W,.3)+J*123,FMath::Lerp(U,W,.7)-J*123,10,11,Side);
            A.Beam(FMath::Lerp(U,W,.3)-J*123,FMath::Lerp(U,W,.7)+J*123,10,11,Side);
        }
        return;
    }
    if (Ghost)
    {
        A.Beam(U,W,315,26,Paint,K);
        for (int S:{-1,1}) A.Beam(U+J*(S*156)+K*26,W+J*(S*156)+K*26,13,17,Mul(Paint,1.5),K);
        return;
    }
    const bool Heavy=Kind==Girder;
    const C Main=Stress?Paint:Heavy?Hue(0x527684):Hue(0xA65630);
    A.Beam(U+K*3,W+K*3,314,18,Iron,K);
    for (int I0=0;I0<14;++I0)
    {
        V O=FMath::Lerp(U,W,(I0+.5)/14.);
        const double Alt=.87+.06*((I0*7+3)%5);
        const C Surface=Heavy?Hue(0x748C91):Hue(0xDCA461);
        const C Top=Mul(Stress?Mix(Surface,Paint,.79):Surface,Alt);
        A.Prism(O+K*14,I*(V::Dist(U,W)/28.-.75),J*153,K*7,Top);
        if ((I0>=2 && I0<=5) || (I0>=9 && I0<=12))
            A.Face(O+K*21.4,I*(V::Dist(U,W)/28.-1),J*4,Hue(0xF5E7BC));
    }
    for (int S:{-1,1})
    {
        V P0=U+J*(S*143.),P1=W+J*(S*143.);
        A.Beam(P0-K*9,P1-K*9,30,43,Main,K);
        A.Beam(P0+K*24,P1+K*24,26,16,Stress?Paint:Bronze,K);
        A.Beam(P0-K*29,P1-K*29,40,10,Heavy?Side:Mul(Main,.7),K);
        for (int L=0;L<4;++L)
        {
            const V B=FMath::Lerp(P0,P1,(L+.5)*.25);
            A.Beam(B-K*28,B+K*28,31,11,Stress?Mul(Main,.66):Iron,K);
            A.Rod(B+J*(S*15),B+J*(S*20),5,Hue(0xFFE0A0),6);
            A.Prism(B+K*36,I*13,J*12,K*4,Iron);
            if (Heavy)
            {
                const double F=V::Dist(U,W)*.12;
                A.Beam(B-K*23-I*F+J*(S*17),B+K*12+I*F+J*(S*17),6,8,Bronze);
            }
        }
        // Low safety rail, gaps between bays deliberately show the joints.
        for (double T:{.08,.5,.92})
        {
            const V P=FMath::Lerp(P0,P1,T);
            A.Beam(P+K*27,P+K*72,10,11,Iron);
        }
        A.Beam(FMath::Lerp(P0,P1,.06)+K*71,FMath::Lerp(P0,P1,.94)+K*71,9,8,Stress?Main:Hue(0xF3B54B));
    }
}

void Van(FArt& A,V Centre,double Pitch,double Roll,double Yaw,double Drive,double Time,bool bNight)
{
    const FQuat Q=FRotator(Pitch,Yaw,Roll).Quaternion();
    auto Rotate=[&](V R){return Q.RotateVector(R);};
    auto Pt=[&](double I,double J,double K){return Centre+Rotate(V(I,J,K));};
    auto Box=[&](double I,double J,double K,double L,double W,double H,C Ink)
    {
        A.Prism(Pt(I,J,K),Rotate(X(L*.5)),Rotate(Y(W*.5)),Rotate(Z(H*.5)),Ink);
    };
    auto Line=[&](V P0,V P1,double R,C Ink){A.Rod(Centre+Rotate(P0),Centre+Rotate(P1),R,Ink,6);};
    const C Tire=Hue(0x182232),Trim=Hue(0x293746),Yolk=Hue(0xFFAF26),Edge=Hue(0xBE5621);
    const C Canvas=Hue(0xFFF0C8),White=Hue(0xFFFDF1),Glass=Hue(0x28566B),Glimmer=Hue(0x74C2CC);
    const C Red=Hue(0xD84325),Metal=Hue(0x8EA7A3);
    Box(0,0,47,335,145,24,Trim);
    Box(-4,0,63,343,161,16,Edge);
    Box(-68,0,123,216,167,115,Yolk);
    Box(-68,0,185,218,171,14,Canvas);
    Box(-68,0,92,218,169,24,Red);
    Box(-68,0,82,218,170,6,Canvas);
    Box(106,0,92,126,161,59,Yolk);
    Box(86,0,138,94,151,81,Glass);
    Box(86,0,176,105,169,16,Yolk);
    Box(148,0,103,47,163,37,Yolk);
    Box(170,0,88,7,90,36,Trim);
    for (int I=0;I<3;++I) Box(175,0,79+10*I,6,85,3,Metal);
    Box(175,0,56,18,181,19,Trim);
    Box(185,0,58,4,45,13,Canvas);
    Box(-178,0,51,16,183,16,Trim);
    Box(137,0,144,5,127,36,Glimmer);
    Box(140,0,145,6,6,53,Trim);
    Box(137,0,167,15,169,9,Edge);
    Box(98,0,188,60,81,11,Trim);
    Box(98,0,196,47,69,12,Canvas);
    for (int J:{-1,1})
    {
        Box(86,J*78,145,77,8,42,Glimmer);
        Box(62,J*83,146,17,6,41,Glass);
        Box(94,J*83,146,7,5,52,Trim);
        Box(134,J*78,146,9,12,52,Yolk);
        Box(69,J*82,105,21,6,7,Trim);
        Box(115,J*96,134,8,29,6,Trim);
        Box(118,J*110,140,11,13,26,Trim);
        Box(170,J*63,97,16,28,25,Canvas);
        Box(179,J*63,97,3,18,17,bNight?White:Hue(0xFFF1AC));
        Box(-178,J*62,81,10,21,26,Red);
        Box(-69,J*85,139,85,9,51,Canvas);
        for (double D:{-1.,1.})
            Line(V(-69+D*39,J*91,161),V(-69,J*91,133),4,Red);
        for (int I:{-157,19})
        {
            Box(I,J*85,128,8,8,115,Edge);
            Box(I,J*90,117,11,5,15,Trim);
        }
        for (int I:{-1,1})
        {
            const double B=I*Axle;
            A.Rod(Pt(B,J*57,38),Pt(B,J*94,38),38,Tire,16);
            A.Rod(Pt(B,J*95,38),Pt(B,J*101,38),23,Metal,12);
            A.Rod(Pt(B,J*101,38),Pt(B,J*105,38),13,Trim,8);
            for (int K=0;K<6;++K)
            {
                const double T=K*Circle/6.-Drive/38.;
                const double D=B+FMath::Cos(T)*17, E=38+FMath::Sin(T)*17;
                Box(D,J*102,E,4,5,4,Trim);
            }
            Box(B,J*83,79,94,25,8,Edge);
        }
    }
    // Two tied parcels in a shallow roof rack.
    Box(-69,0,196,187,135,11,Trim);
    for (int I:{-1,1})
    {
        const double K=-68+I*40;
        Box(K,0,218,72,98,41,I>0?Hue(0xBB7341):Hue(0xD99851));
        Box(K,0,219,11,100,44,Canvas);
        Box(K,0,220,75,10,43,Canvas);
        Box(K,0,229,6,100,28,Edge);
    }
    Box(-15,0,243,10,120,7,Trim);
    if (bNight)
    {
        const double U=.6+.4*FMath::Sin(4.*Time);
        Box(95,0,203,18,25,6,Mix(Yolk,White,U));
    }
}
} // namespace Ridge
