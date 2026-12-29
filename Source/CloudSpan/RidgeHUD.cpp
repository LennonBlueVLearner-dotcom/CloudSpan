#include "RidgeSession.h"
#include "SpanWalkway.h"
#include "GameFramework/Character.h"
#include "RidgeArt.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"

namespace Ridge
{
namespace
{
struct FUI
{
    UCanvas* Canvas;
    FSession& G;
    double S;
    C Ink=Hue(0x102E33), Ivory=Hue(0xFFF5DB), Mint=Hue(0x7BE7C9),Teal=Hue(0x1B514F);
    C Blue=Hue(0x2B5458),Light=Hue(0xB6D1C5),Sun=Hue(0xFFBD47),Coral=Hue(0xFF8060),Red=Hue(0xBA4633);
    TArray<FCanvasUVTri> Surface;

    FUI(UCanvas* In,FSession& Session):Canvas(In),G(Session),S(Session.Scale){Surface.Reserve(512);}
    ~FUI(){Flush();}
    void Flush()
    {
        if (Surface.IsEmpty()) return;
        Canvas->K2_DrawTriangle(nullptr,Surface);
        Surface.Reset();
    }
    void Txt(double I,double J,const FString& Str,double Size,C Paint,bool Center=false,bool Bold=false)
    {
        Flush();
        if (Str.IsEmpty())return;
        const UFont* Asset=GEngine->GetMediumFont();
        FSlateFontInfo Font=Asset->GetLegacySlateFontInfo();
        Font.Size=FMath::Max(8.f,FMath::RoundToFloat(float(Size*S*.75)));
        if (Bold) Font.TypefaceFontName=TEXT("Bold");
        FCanvasTextItem Item(P(FMath::RoundToDouble(I*S),FMath::RoundToDouble(J*S)),FText::FromString(Str),Font,Paint);
        Item.bCentreX=Center;Item.bCentreY=true;
        Canvas->DrawItem(Item);
    }
    void Triangle(P A,P B,P D,C Paint)
    {
        FCanvasUVTri T{};
        T.V0_Pos=A*S;T.V1_Pos=B*S;T.V2_Pos=D*S;
        T.V0_Color=T.V1_Color=T.V2_Color=Paint;
        Surface.Add(T);
    }
    void Line(P A,P B,double Width,C Paint)
    {
        const P D=(B-A).GetSafeNormal();
        const P W(-D.Y*Width*.5,D.X*Width*.5);
        Triangle(A+W,A-W,B-W,Paint);Triangle(B-W,B+W,A+W,Paint);
    }
    void Dot(P O,double R,C Paint,int Sides=20)
    {
        P Prev=O+P(R,0);
        for (int I=1;I<=Sides;++I)
        {
            const double T=Circle*I/Sides;
            const P Next=O+P(FMath::Cos(T),FMath::Sin(T))*R;
            Triangle(O,Prev,Next,Paint); Prev=Next;
        }
    }
    void Tile(double I,double J,double W,double H,C Paint,double Radius=0.)
    {
        if (W<=0 || H<=0) return;
        if (Radius<1)
        {
            Triangle(P(I,J),P(I+W,J),P(I+W,J+H),Paint);
            Triangle(P(I+W,J+H),P(I,J+H),P(I,J),Paint);return;
        }
        const double R=FMath::Min(Radius,FMath::Min(W,H)*.5);
        const P Centre(I+.5*W,J+.5*H);
        const P Corners[4]={P(I+W-R,J+H-R),P(I+R,J+H-R),P(I+R,J+R),P(I+W-R,J+R)};
        P Prev(I+W,J+R);
        for (int K=0;K<4;++K)
        {
            for (int B=0;B<=5;++B)
            {
                const double Angle=(K+B*.2)*Circle*.25;
                const P Next=Corners[K]+R*P(FMath::Cos(Angle),FMath::Sin(Angle));
                Triangle(Centre,Prev,Next,Paint);
                Prev=Next;
            }
        }
    }
    void Fade()
    {
        Flush();
        FCanvasTileItem Item(P(0,0),P(Canvas->SizeX,Canvas->SizeY),C(.006f,.025f,.036f,.63f));
        Item.BlendMode=SE_BLEND_Translucent;Canvas->DrawItem(Item);
    }
    void Hot(EButton Button,double I,double J,double W,double H)
    {
        G.Buttons.Add(FClickRect{Button,P(I,J),P(I+W,J+H)});
    }
    bool Over(EButton B) const {return G.OnButton==B;}
    void Small(EButton B,double I,double J,double W,const FString& Label,bool Lit=false)
    {
        const C Fill=Lit?Mint:Over(B)?Blue:Ink;
        Tile(I,J,W,42,Fill,12);
        Txt(I+W*.5,J+20,Label,18,Lit?Ink:Ivory,true,true);
        Hot(B,I,J,W,42);
    }
    void Go(EButton B,double I,double J,double W,double H,const FString& Label,C Fill)
    {
        if (Over(B)) Fill=Mix(Fill,Ivory,.31);
        Tile(I,J,W,H,Fill,15);
        Triangle(P(I+19,J+H*.5-9),P(I+19,J+H*.5+9),P(I+33,J+H*.5),Ink);
        Txt(I+W*.5+11,J+H*.5-1,Label,22,Ink,true,true);Hot(B,I,J,W,H);
    }
    void Seal(double I,double J)
    {
        Dot(P(I,J),30,Sun,32);
        Triangle(P(I-24,J+9),P(I-5,J-14),P(I+15,J+9),Ink);
        Triangle(P(I-11,J+9),P(I+11,J-8),P(I+24,J+9),Teal);
        Triangle(P(I-12,J-5),P(I-5,J-14),P(I+3,J-5),Ivory);
        Line(P(I-18,J+13),P(I+17,J+13),3,Ink);
    }
    void Tool(EButton B,int32 Number,double I,double J,double W,const FString& Name,const FString& Cost)
    {
        const bool Active=G.Tool==Number-1;
        const C Paint=Active?Ink:Ivory;
        const C Fill=Active?Ivory:Over(B)?Blue:Ink;
        const C Stroke=Active?Teal:Mint;
        Tile(I,J,W,70,Fill,13);
        Tile(I+11,J+9,23,23,Active?Sun:Blue,6);
        Txt(I+22,J+20,FString::FromInt(Number),16,Paint,true,true);
        const P O(I+23,J+51);
        if (Number==1)
        {
            Line(O+P(-12,7),O+P(12,7),3,Stroke);
            Line(O+P(-12,7),O-P(0,10),3,Stroke);
            Line(O+P(12,7),O-P(0,10),3,Stroke);
        }
        if (Number==2) for (int K=-1;K<=1;++K) Tile(O.X-11,O.Y+7*K-2,22,4,Stroke);
        if (Number==3)
        {
            for (int K:{-1,1}) Line(O+P(-11,8*K),O+P(11,8*K),4,Stroke);
            Line(O-P(0,8),O+P(0,8),5,Stroke);
        }
        if (Number==4)
        {
            Line(O-P(8,8),O+P(8,8),4,Active?Red:Coral);
            Line(O+P(-8,8),O+P(8,-8),4,Active?Red:Coral);
        }
        Txt(I+44,J+21,Name,21,Paint,false,true);
        Txt(I+44,J+49,Cost,16,Active?Teal:Light);
        Hot(B,I,J,W,70);
    }
    void Arrow(P From,P To,double Size,C Paint)
    {
        const P D=(To-From).GetSafeNormal(),N(-D.Y,D.X);
        Line(From,To-D*Size,4,Paint);
        Triangle(To,To-D*Size+N*(Size*.55),To-D*Size-N*(Size*.55),Paint);
    }
    void Dashed(P A,P B,C Paint,double Gap=16.)
    {
        const P D=(B-A).GetSafeNormal();
        const double L=P::Distance(A,B);
        for (double K=0;K<L;K+=Gap) Line(A+D*K,A+D*FMath::Min(K+Gap*.58,L),3,Paint);
    }
    void Key(double I,double J,double W,const FString& Comb,const FString& Label)
    {
        Tile(I,J-17,W,34,Blue,8);
        Txt(I+W*.5,J-1,Comb,17,Mint,true,true);
        Txt(I+W+15,J-1,Label,19,Ivory);
    }
};
FString Percent(double X0)
{
    if (X0>1.+1.e-8 && X0<1.005) return TEXT(">100%");
    return FString::Printf(TEXT("%.0f%%"),100.*X0);
}
FString LimitText(ESpanLimit Reason)
{
    switch (Reason)
    {
    case ESpanLimit::Tension:return TEXT("拉力");
    case ESpanLimit::Compression:return TEXT("压力");
    case ESpanLimit::Shear:return TEXT("剪力");
    case ESpanLimit::Torsion:return TEXT("扭矩");
    case ESpanLimit::Bending:return TEXT("弯矩");
    case ESpanLimit::Detached:return TEXT("悬空");
    default:return TEXT("载荷");
    }
}
} // namespace

void FSession::RenderHUD(UCanvas* Canvas)
{
    Buttons.Reset();
    if (bHide && !bHelp && !bQuit) return;
    Scale=FMath::Max(.25,FMath::Min(Canvas->SizeX/1600.,Canvas->SizeY/900.));
    UiW=Canvas->SizeX/Scale;UiH=Canvas->SizeY/Scale;
    FUI A(Canvas,*this);
    const double Mid=UiW*.5,Y0=UiH-111.;
    const auto& Info=Inspector();
    const bool Build=Phase==EFlow::Build, Fail=Phase==EFlow::Crash, Won=Phase==EFlow::Delivered;
    const C Paper=A.Ivory,Ink=A.Ink,Green=A.Mint,Gold=A.Sun;
    if (Trial.bOn)
    {
        if (Trial.bHidden) return;
        const FTrail& S=Trial;
        const auto* Walk=H.Walkway.Get();
        const bool Grounded=Walk->GroundedCharacters>0;
        const double Ratio=Walk->LastReport.PeakRatio;
        const C LoadColor=Ratio>1.?A.Coral:Ratio>.93?Gold:Green;
        A.Tile(32,28,366,92,Ink,19);
        A.Seal(81,74);
        A.Txt(127,55,S.bFrail?TEXT("栈桥试跑   /   危桥"):TEXT("栈桥试跑   /   加固桥"),24,Paper,false,true);
        A.Txt(127,91,TEXT("16 m    ·    总重 100 kg"),18,A.Light);
        A.Tile(UiW-362,28,330,92,Ink,19);
        A.Txt(UiW-337,56,Walk->bBroken?TEXT("断裂时负荷"):Grounded?TEXT("角色在桥上"):TEXT("桥梁自重"),19,A.Light);
        A.Txt(UiW-113,55,FString::Printf(TEXT("%.2f%%"),Ratio*100.),22,LoadColor,true,true);
        A.Tile(UiW-337,84,280,11,A.Blue,5.);
        A.Tile(UiW-337,84,280*Sat(Ratio),11,LoadColor,5.);
        // A top-down strip mirrors the same risk intervals as the paint on the deck.
        const double Left=Mid-202.,Width=404.;
        A.Tile(Left-28,33,Width+56,65,Ink,19.);
        A.Tile(Left,60,Width,11,A.Blue,5.);
        for (const auto& Band:S.Danger)
        {
            A.Tile(Left+(Band.X+800.)/1600.*Width,58,(Band.Y-Band.X)/1600.*Width,15,A.Coral,4.);
        }
        const double Pin=Left+Width*Sat((H.Walker->GetActorLocation().X+800.)/1600.);
        A.Dot(P(Pin,65),12,Ink);
        A.Dot(P(Pin,65),8.5,S.bLost?A.Coral:S.bWon?Green:Paper);
        A.Tile(32,131,192,42,Ink,12);
        A.Txt(128,151,TEXT("F2    返回架桥"),18,Paper,true,true);
        A.Tile(UiW-220,131,188,42,S.bAuto?Green:Ink,12);
        A.Txt(UiW-126,151,S.bAuto?TEXT("G   辅助跳跃  开"):TEXT("G   辅助跳跃  关"),18,S.bAuto?Ink:Paper,true,true);
        const double Bar=UiH-102.;
        A.Tile(Mid-538,Bar,1076,73,Ink,20);
        A.Key(Mid-514,Bar+36,94,TEXT("A  /  D"),TEXT("左右移动"));
        A.Key(Mid-301,Bar+36,85,TEXT("空格"),S.bWon || S.bLost?TEXT("重试"):TEXT("跳跃"));
        A.Key(Mid-126,Bar+36,82,TEXT("1  /  2"),TEXT("加固桥 / 危桥"));
        A.Key(Mid+141,Bar+36,62,TEXT("R"),TEXT("重置"));
        A.Key(Mid+303,Bar+36,62,TEXT("C"),S.bFar?TEXT("近景"):TEXT("全景"));
        if (S.bLost || S.bWon)
        {
            const FString Outcome=S.bWon?FString::Printf(TEXT("投递完成   ·   起跳 %d 次   ·   最高负荷 %.1f%%"),S.JumpCount,S.Peak*100.):
                Walk->bBroken?TEXT("桥面已断裂，按空格重试或按 1 换加固桥"):TEXT("邮差跌入峡谷，按空格重试");
            A.Tile(Mid-267.,Bar-80,534.,61,Ink,17.);
            A.Txt(Mid,Bar-51,Outcome,22,S.bWon?Green:A.Coral,true,true);
        }
        else
        {
            const FString HintLine=S.bFrail?
                (S.bAuto?TEXT("按住 D 向右跑，辅助跳跃会在危险段前起跳"):TEXT("按住 D 向右跑，在绿色箭头处起跳，越过两段红区")):
                TEXT("斜撑已装好，按住 D 跑向右岸邮旗");
            A.Tile(Mid-290.,Bar-60,580.,45,Ink,14.);
            A.Txt(Mid,Bar-39,HintLine,20,S.bFrail?Paper:Green,true);
        }
        return;
    }
    auto Socket=[&](int32 Id){return Project(Marker(Id))/Scale;};
    if (Build && !bFollow)
    {
        if (Tool!=Eraser)
        {
            // Fine construction guides are kept on the front side, aligned with the actual bolts.
            if (Tool==Brace)
            {
                for (int32 I=0;I<Map.N;++I)
                {
                    if (FRoute::Find(Pieces,Key(Row+I,Row+I+1))<0)
                        A.Dashed(Socket(Row+I),Socket(Row+I+1),A.Light,23.);
                }
            }
            if (bGuide && Hint.A>=0)
            {
                const P U=Socket(Hint.A),W=Socket(Hint.B);
                A.Line(U,W,7,Ink);A.Dashed(U,W,Gold,19.);
            }
            if (Start>=0)
            {
                const auto End=Hover>=0?Socket(Hover):Cursor/Scale;
                if (P::Distance(Socket(Start),End)<UiW)
                    A.Dashed(Socket(Start),End,bOver || !Reason.IsEmpty()?A.Coral:Green,14.);
            }
            for (const FSpanJoint& J:Map.Joints)
            {
                const int32 Id=J.Id;
                if (Tool!=Brace && Id>=Row) continue;
                const P Pt=Socket(Id);
                if (Pt.X<1 || Pt.Y<1 || Pt.X>UiW || Pt.Y>UiH) continue;
                const bool Valid=Start<0 || Map.Allows(FPiece(Id,Start,Tool));
                const bool Selected=Id==Start,Over=Hover==Id;
                const bool Suggested=bGuide && (Id==Hint.A || Id==Hint.B);
                const double R=Selected||Over?16.:Suggested?14.:J.bFixed?12.:Valid?9.:6.;
                C Fill=Selected?Green:Over?(Valid?Paper:A.Coral):Suggested?Gold:J.bFixed?Gold:Valid?Paper:A.Light;
                if (Suggested || Selected)
                {
                    const double R0=R+7.+2.8*FMath::Sin(6.*Now);
                    A.Dot(Pt,R0,Selected?Green:Gold);
                    A.Dot(Pt,R0-3.,Ink);
                }
                A.Dot(Pt,R+2.,Ink);
                A.Dot(Pt,R,Fill);
                A.Dot(Pt,R*.54,Selected?A.Teal:Ink);
                if (Over || Selected) A.Dot(Pt,4.,Fill);
            }
        }
        else
        {
            if (bGuide && Hint.A>=0 && Target<0)
            {
                const P U=Socket(Hint.A),W=Socket(Hint.B);
                A.Line(U,W,7,Ink); A.Dashed(U,W,Gold,19.);
            }
            for (const auto& B:Cut.Breaks)
            {
                const P Pt=(Socket(B.Id/100)+Socket(B.Id%100))*.5;
                A.Dot(Pt,16.,Ink);
                A.Line(Pt-P(7,7),Pt+P(7,7),4,A.Coral);
                A.Line(Pt+P(-7,7),Pt+P(7,-7),4,A.Coral);
            }
        }
    }
    if (bHeat && !Fail && !Won && !bFollow && Tool!=Eraser)
    {
        const int32 Critical=Build?Info.Critical:Live.CriticalId;
        const auto& States=Build?Info.Worst.Members:Live.Members;
        const FSpanMemberState* State=States.FindByPredicate([&](const FSpanMemberState& M){return M.Id==Critical;});
        if (State)
        {
            const P U=Socket(Critical/100),W=Socket(Critical%100);
            const P PeakPoint=FMath::Lerp(U,W,State->PeakAlpha);
            const double XX=FMath::Clamp(PeakPoint.X,126.,UiW-126.),YY=FMath::Clamp(PeakPoint.Y-108.,169.,UiH-232.);
            const C Highlight=State->Ratio>1.?A.Coral:Gold;
            A.Line(P(XX,YY+15),PeakPoint-P(0,20),4,Ink);
            A.Arrow(P(XX,YY+15),PeakPoint-P(0,19),12,Highlight);
            A.Tile(XX-92,YY-22,184,44,Ink,11);
            A.Txt(XX,YY-1,LimitText(State->Limit)+TEXT("  ")+Percent(State->Ratio),22,Highlight,true,true);
        }
    }
    // Route label and resource readouts.
    A.Tile(32,28,410,91,Ink,20);
    A.Seal(80,73);
    A.Txt(126,54,FString::Printf(TEXT("云脊邮路   /   %02d   %s"),Map.Level+1,*Map.Name),23,Paper,false,true);
    A.Txt(127,90,FString::Printf(TEXT("%d m    ·    %.1f t    ·    %s"),4*Map.N,Map.Mass*.001,Map.Wind>0?TEXT("侧风"):TEXT("微风")),18,A.Light);
    A.Small(EButton::Prev,Mid-137,34,42,TEXT("<"));
    A.Tile(Mid-87,34,174,42,Ink,12);
    for (int I=0;I<Stages;++I)
    {
        const P O(Mid-54+36*I,55);
        A.Dot(O,Map.Level==I?10.:6.,Map.Level==I?Gold:H.Progress->Best[I]>0?Green:A.Blue);
        if (I!=Stages-1) A.Line(O+P(13,0),O+P(23,0),2,A.Blue);
    }
    A.Small(EButton::Next,Mid+95,34,42,TEXT(">"));
    const double Rx=UiW-420.;
    const double Ratio=Build?Info.Peak:Phase==EFlow::Drive?Live.PeakRatio:PeakSoFar;
    const C Gauge=Ratio>1.?A.Coral:Ratio>=.85?Gold:Green;
    A.Tile(Rx,28,388,91,Ink,20);
    A.Txt(Rx+24,51,bHasPreview?TEXT("改动后预算"):TEXT("已用预算"),17,A.Light);
    A.Txt(Rx+24,86,FString::Printf(TEXT("%d / %d"),Map.Cost(Pieces)+PriceChange,Map.Budget),28,bOver?A.Coral:Paper,false,true);
    A.Tile(Rx+159,47,2,54,A.Blue);
    A.Txt(Rx+182,51,Build?(Info.bConnected?TEXT("过车峰值"):TEXT("自重峰值")):Phase==EFlow::Drive?TEXT("当前负荷"):TEXT("实测峰值"),17,A.Light);
    A.Txt(Rx+182,86,Percent(Ratio),28,Gauge,false,true);
    A.Tile(Rx+278,80,88,10,A.Blue,5);
    A.Tile(Rx+278,80,88*Sat(Ratio),10,Gauge,5);
    if (Build) A.Small(EButton::Trail,32,132,166,TEXT("F2   栈桥试跑"));
    A.Small(EButton::Help,UiW-120,132,88,TEXT("F1  帮助"));
    A.Small(EButton::Mute,UiW-227,132,99,H.Progress->bMuted?TEXT("M  开声"):TEXT("M  静音"));
    if (Build)
    {
        const double L=Mid-603.;
        A.Tile(L,Y0,1206,90,Ink,22);
        A.Tool(EButton::BraceTool,1,L+10,Y0+10,134,TEXT("支撑"),TEXT("2–5 点"));
        A.Tool(EButton::DeckTool,2,L+149,Y0+10,141,TEXT("木桥面"),TEXT("4 点"));
        A.Tool(EButton::SteelTool,3,L+295,Y0+10,141,TEXT("钢桥面"),TEXT("11 点"));
        A.Tool(EButton::CutTool,4,L+441,Y0+10,123,TEXT("拆除"),TEXT("返还"));
        A.Tile(L+579,Y0+19,2,52,A.Blue);
        A.Small(EButton::Undo,L+591,Y0+24,99,TEXT("Z   撤销"));
        A.Small(EButton::Redo,L+690,Y0+24,99,TEXT("Y   重做"));
        A.Small(EButton::Tip,L+794,Y0+24,96,TEXT("G   引导"),bGuide);
        A.Small(EButton::Heat,L+896,Y0+24,96,TEXT("H   受力"),bHeat);
        A.Go(EButton::Go,L+1006,Y0+12,187,66,Survey.Pass()?TEXT("发车   空格"):TEXT("试车   空格"),Survey.Pass()?Green:Gold);
        FString Line;
        C Label=Paper;
        if (Now<ToastUntil) {Line=Toast;Label=Gold;}
        else if (bFollow) Line=TEXT("按 C 返回全桥视角，继续建造");
        else if (!Reason.IsEmpty()){Line=Reason;Label=A.Coral;}
        else if (bHasPreview)
        {
            const FString Effect=PriceChange>0?FString::Printf(TEXT("花费 %d 点"),PriceChange):
                FString::Printf(TEXT("返还 %d 点"),-PriceChange);
            if (Tool==Eraser)
            {
                Line=FString::Printf(TEXT("拆除 1 件  ·  连带掉落 %d 件  ·  %s"),Cut.Breaks.Num()-1,*Effect);
                Label=A.Coral;
            }
            else if (Survey.bConnected!=Proposed.bConnected)
                Line=FString::Printf(TEXT("接通桥面   ·   %s   ·   过车峰值 %s"),*Effect,*Percent(Proposed.Peak));
            else Line=FString::Printf(TEXT("%s   ·   %s   ·   %s从 %s 变为 %s"),
                bReplace?TEXT("替换桥面"):TEXT("点击安装"),*Effect,Proposed.bConnected?TEXT("过车峰值"):TEXT("自重峰值"),
                *Percent(Survey.Peak),*Percent(Proposed.Peak));
        }
        else if (Tool==Eraser && bGuide) {Line=TEXT("预算紧张，先查看金色虚线处的拆除影响");Label=Gold;}
        else if (Tool==Eraser) Line=TEXT("悬停查看连带影响，点红色构件拆除，右键退出");
        else if (bGuide) {Line=TEXT("连接闪烁的两个接点，跟随金色虚线施工");Label=Gold;}
        else if (Start>=0) Line=TEXT("选择第二个接点，悬停查看结果，右键取消");
        else if (Survey.Pass()) {Line=TEXT("桥面已连通，预计全程可通行");Label=Green;}
        else if (Survey.Gap>=0) Line=TEXT("用桥面连接上排相邻两点，补齐路面缺口");
        else if (!Survey.Rest.DetachedIds.IsEmpty()) Line=TEXT("有支撑悬空，接到桥面或两岸桥台才能试车");
        else if (Tool==Brace) Line=TEXT("连接下排金色桥台和上排相邻白点，给桥面加斜撑");
        else Line=TEXT("点击上排相邻两点安装或替换桥面");
        double TextWidth=0.;
        for (TCHAR Ch:Line) TextWidth+=Ch<128? (Ch==' '?6.:12.):21.;
        const double W=FMath::Max(432.,TextWidth+46.);
        A.Tile(Mid-W*.5,Y0-60,W,45,Ink,14);
        A.Txt(Mid,Y0-39,Line,20,Label,true);
        if (bHeat)
        {
            const double I=32,J=UiH-255;
            A.Tile(I,J,209,79,Ink,13);
            A.Txt(I+15,J+20,TEXT("负荷 / 构件额定值"),17,Paper);
            for (int K=0;K<40;++K) A.Tile(I+16+K*4.4,J+35,4.7,9,Heat(K/39.));
            A.Txt(I+16,J+59,TEXT("0"),15,A.Light);
            A.Txt(I+109,J+59,TEXT("65%"),15,A.Light);
            A.Txt(I+149,J+59,TEXT("100%"),15,A.Coral);
        }
    }
    else
    {
        if (Phase==EFlow::Drive)
        {
            const double L=Mid-428.;
            A.Tile(L,Y0+8,856,78,Ink,18);
            A.Txt(L+26,Y0+45,bPaused?TEXT("已暂停"):TEXT("运送中"),23,Paper);
            A.Tile(L+117,Y0+42,216,10,A.Blue,5);
            A.Tile(L+117,Y0+42,216*Step/Map.EndStep(),10,Gold,5);
            A.Small(EButton::Speed,L+354,Y0+26,106,FString::Printf(TEXT("F   %g x"),PlayRate));
            A.Small(EButton::Camera,L+462,Y0+26,108,bFollow?TEXT("C   全景"):TEXT("C   跟车"),bFollow);
            A.Small(EButton::Heat,L+577,Y0+26,103,TEXT("H   受力"),bHeat);
            A.Go(EButton::Go,L+694,Y0+18,150,58,bPaused?TEXT("继续"):TEXT("暂停"),Gold);
        }
        else
        {
            const double L=Mid-417.;
            A.Tile(L,Y0-17,834,108,Ink,21);
            A.Dot(P(L+56,Y0+36),29,Won?Green:A.Coral,28);
            if (Won)
            {
                A.Line(P(L+42,Y0+36),P(L+53,Y0+48),5,Ink);
                A.Line(P(L+53,Y0+48),P(L+72,Y0+24),5,Ink);
            }
            else
            {
                A.Line(P(L+56,Y0+19),P(L+56,Y0+40),6,Ink);
                A.Dot(P(L+56,Y0+50),3.6,Ink);
            }
            const FString Title=Won?TEXT("邮件已送达"):TEXT("桥梁超载");
            const FString Text=Won?FString::Printf(TEXT("全程峰值 %s   ·   个人最低 %d 点"),*Percent(PeakSoFar),H.Progress->Best[Map.Level]):
                FString::Printf(TEXT("首处断裂 %d—%d   ·   共掉落 %d 件"),FirstBroken/100,FirstBroken%100,Falls.Breaks.Num());
            A.Txt(L+104,Y0+14,Title,26,Won?Green:A.Coral,false,true);
            A.Txt(L+104,Y0+55,Text,19,Paper);
            A.Small(Won?EButton::Retry:EButton::Plan,L+444,Y0+16,155,Won?TEXT("R  改进方案"):TEXT("参考方案"));
            A.Go(EButton::Go,L+614,Y0+5,201,65,Won?(Map.Level==Stages-1?TEXT("返回首关"):TEXT("下一关")):TEXT("返回施工"),Won?Green:Gold);
        }
    }
    if (bCapture && H.Run==TEXT("Movie") && Cursor.X>=0 && Build)
    {
        const P Pt=Cursor/Scale+P(10,8);
        A.Triangle(Pt,Pt+P(7,32),Pt+P(26,20),Ink);
        A.Triangle(Pt+P(3,5),Pt+P(9,28),Pt+P(22,20),Paper);
    }
    if (bHelp || bQuit)
    {
        A.Fade();Buttons.Reset();
        if (bHelp)
        {
            const double I=Mid-452.,J=UiH*.5-319.;
            A.Tile(I,J,904,638,Ink,29);
            A.Seal(I+65,J+62);
            A.Txt(I+117,J+42,TEXT("云脊邮路"),29,Gold,false,true);
            A.Txt(I+117,J+81,TEXT("用有限预算修桥，让邮车安全抵达对岸。"),20,Paper);
            A.Tile(I+37,J+117,830,2,A.Blue);
            A.Txt(I+42,J+152,TEXT("先补桥面，再架支撑"),24,Green);
            A.Txt(I+42,J+194,TEXT("左键依次点两个接点，也可按住拖动。金色接点固定在桥台上。"),20,Paper);
            A.Txt(I+42,J+229,TEXT("桥面连上排相邻点。支撑至少一端在下排，横向最多跨一格。"),20,Paper);
            A.Txt(I+42,J+264,TEXT("悬停预估改动。超过 100% 会断裂，拆除前标红所有受影响的构件。"),20,Paper);
            A.Txt(I+42,J+299,TEXT("试车失败可回到原方案。进入下一关后，之前的方案会自动保存。"),20,Paper);
            A.Key(I+42,J+358,106,TEXT("1 / 2 / 3 / 4"),TEXT("支撑、木桥面、钢桥面、拆除"));
            A.Key(I+475,J+358,111,TEXT("空格 / R"),TEXT("发车或暂停 / 返回或重置"));
            A.Key(I+42,J+405,106,TEXT("G / H"),TEXT("分步引导 / 受力图"));
            A.Key(I+475,J+405,111,TEXT("Z / Y"),TEXT("撤销 / 重做"));
            A.Key(I+42,J+452,106,TEXT("Q E / W S"),TEXT("转动视角 / 调整俯角"));
            A.Key(I+475,J+452,111,TEXT("滚轮 / Home"),TEXT("缩放 / 重置镜头"));
            A.Key(I+42,J+499,106,TEXT("Tab / Enter"),TEXT("切换关卡 / 装配参考方案"));
            A.Key(I+475,J+499,111,TEXT("C / F10"),TEXT("跟车 / 隐藏界面"));
            A.Small(EButton::Quit,I+38,J+560,142,TEXT("退出游戏"));
            A.Small(EButton::Trail,I+316,J+560,221,TEXT("F2   栈桥试跑"));
            A.Go(EButton::Close,I+646,J+552,217,58,TEXT("继续   F1"),Gold);
        }
        else
        {
            const double I=Mid-241.,J=UiH*.5-106.;
            A.Tile(I,J,482,212,Ink,25);
            A.Txt(Mid,J+51,TEXT("退出云脊邮路？"),27,Paper,true);
            A.Txt(Mid,J+94,TEXT("本机保留各关的施工方案和最低通关成本。"),18,A.Light,true);
            A.Small(EButton::Close,I+32,J+137,167,TEXT("取消   Esc"));
            A.Go(EButton::Quit,I+254,J+129,198,56,TEXT("退出   Enter"),Gold);
        }
    }
}
} // namespace Ridge
