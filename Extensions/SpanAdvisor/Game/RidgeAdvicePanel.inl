void AdvicePanel()
    {
        const auto& D=G.Desk;
        const auto& M=G.Map;
        const auto& Query=G.H.Advisor;
        const auto& R=D.Selected();
        const bool Ready=D.bSorted && !D.bError;
        const bool Ok=D.CanUse();
        const int32 Count=D.Set.Choices.Num();
        const bool Locked=(D.Steel|D.Timber)!=0;
        const bool Demo=M.Level==3 && D.bReference && (D.Steel==227 || D.Steel==243) && (D.Steel|D.Timber)==255;
        const double X=(G.UiW-1140.)*.5, Y0=(G.UiH-664.)*.5;
        const C Deep=Hue(0x09252A),Steel=Mint,Wood=Sun;
        auto Label=[&](double I,double J,const FString& T,double Size,C Col,bool Center=false,bool Bold=false)
        {
            Txt(X+I,Y0+J,T,Size,Col,Center,Bold);
        };
        auto Box=[&](double I,double J,double W,double H,C Col,double Radius=0.){Tile(X+I,Y0+J,W,H,Col,Radius);};
        auto Btn=[&](EButton B,double I,double J,double W,const FString& Caption,bool Lit=false)
        {
            Box(I,J,W,44,Lit?Mint:Over(B)?Teal:Blue,11);
            Label(I+.5*W,J+21,Caption,18,Lit?Ink:Ivory,true,true);
            Hot(B,X+I,Y0+J,W,44);
        };
        Fade();
        Box(0,0,1140,664,Ink,26.);
        Seal(X+66,Y0+63);
        Label(114,45,TEXT("试铺助手"),30,Ivory,false,true);
        Label(115,82,FString::Printf(TEXT("%02d    %s   /   %d m   /   %.1f t"),M.Level+1,*M.Name,M.N*4,M.Mass*.001),18,Light);
        Label(520,61,TEXT("Tab"),18,Light,true,true);
        Btn(EButton::AdviceOwn,564,40,176,TEXT("沿用我的支撑"),!D.bReference);
        Btn(EButton::AdviceReference,748,40,176,TEXT("改用参考支撑"),D.bReference);
        Btn(EButton::AdviceCancel,954,40,150,TEXT("Esc   返回"));
        Box(36,118,744,304,Deep,18);
        const FPlan& Support=D.bReference?M.Solution:D.Snapshot;
        const int32 Mask=Ready?R.Mask:0;
        const FPlan Plan=AdvisorPlan(M,Support,Mask);
        const double Span=648., Left=84., Width=Span/M.N;
        auto Point=[&](int32 Id)
        {
            const V A=M.Pos(Id);
            return P(X+Left+(A.X+M.Half())*Span/(M.Half()*2.),Y0+274.-A.Z*.19);
        };
        // Side elevation of the actual joints, with a highlighted controlling member.
        for (int32 I=0;I<=M.N;++I)
        {
            const double K=X+Left+I*Width;
            Dashed(P(K,Y0+195),P(K,Y0+389),Hue(0x163C40),11.);
        }
        for (const FPiece& B:Plan)
        {
            if (B.Tool!=Brace) continue;
            const C Paint=Ready && B.Id()==R.CriticalId?Coral:Hue(0x81AAA3);
            Line(Point(B.A),Point(B.B),6.,Paint);
        }
        for (const auto& J:M.Joints)
        {
            if (J.Id<Row) continue;
            const bool Used=Plan.ContainsByPredicate([&](const FPiece& B){return B.A==J.Id || B.B==J.Id;});
            if (!Used && !J.bFixed) continue;
            const P O=Point(J.Id);
            Dot(O,8.,Deep);Dot(O,6.,J.bFixed?Sun:Ivory);Dot(O,2.5,Ink);
            if (J.bFixed) Line(O+P(-11,12),O+P(11,12),4,Sun);
        }
        Label(64,150,Ready?(Demo?(D.Steel==227?TEXT("点第 5 段木桥面，试着把它换成钢"):TEXT("第 5 段换成钢，最高负荷转移到第 4 段")):TEXT("点桥面锁定材料    木 / 钢 / 自动")):TEXT("逐段检查自重与双轴载荷"),18,Ivory,false,true);
        if (Ready && Locked && (Ok || Demo)) Btn(EButton::AdviceClear,613,131,144,TEXT("A   全部解锁"));
        else if (Ready)
        {
            Dot(P(X+610,Y0+151),6.,Coral);
            Label(625,150,TEXT("负荷最高处"),17,Light);
        }
        const double DeckY=248.;
        for (int32 I=0;I<M.N;++I)
        {
            const double K=Left+I*Width;
            const bool IsSteel=!!(Mask&(1<<I)),Pin=!!((D.Timber|D.Steel)&(1<<I));
            const EButton B=static_cast<EButton>(int32(EButton::Bay0)+I);
            const C Fill=IsSteel?Steel:Wood;
            Box(K+2,DeckY,Width-4,38,Ready?(Over(B)?Mix(Fill,Ivory,.49):Fill):Blue,6.);
            Label(K+Width*.5,DeckY+18,Ready?(IsSteel?TEXT("钢"):TEXT("木")):FString::FromInt(I+1),18,Ready?Ink:Light,true,true);
            if (Ready)
            {
                Hot(B,X+K+1,Y0+DeckY-4,Width-2,46);
                const bool Focus=Demo && I==4;
                if (Focus) Box(K+.5*Width-26,388,52,24,Sun,7);
                Label(K+.5*Width,399,Focus?TEXT("第 5 段"):FString::FromInt(I+1),15,Focus?Ink:Light,true,true);
                if (Pin)
                {
                    const double L=K+Width-19.;
                    Box(L-2,DeckY+11,11,11,Ink,4.);
                    Box(L,DeckY+13,7,7,Fill,3.);
                    Box(L-4,DeckY+16,15,10,Ink,2.);
                }
                if (R.CriticalId==Ridge::Key(I,I+1)) Box(K+3,DeckY+42,Width-6,6,Coral,3);
            }
        }
        for (int32 I=0;I<=M.N;++I)
        {
            const P O=Point(I);
            Dot(O,5.,Deep); Dot(O,3.,Ivory);
        }
        if (Ready)
        {
            // Truck at the worst load station. This uses the same axle range as AdvisorQuery().
            const double Centre=R.WorstCaseIndex<0?0.:-M.Half()-Axle+R.WorstCaseIndex*Station;
            const double K=Left+(Centre+M.Half())*Span/(2.*M.Half());
            if (R.WorstCaseIndex>=0)
            {
                const double H=Span*Axle/(2.*M.Half());
                const double W=2.*H+28.;
                Box(K-.5*W,201,W*.64,31,Ivory,4.);
                Box(K-.5*W+W*.64+1,207,W*.36,25,Sun,4.);
                Box(K+W*.14+6,211,W*.36-9,9,Teal,2.);
                Box(K-.5*W-2,229,W+5,6,Sun,2.);
                const P Envelope(X+K-W*.18,Y0+216);
                Line(Envelope+P(-8,-3),Envelope+P(0,2),2,Red);
                Line(Envelope+P(8,-3),Envelope+P(0,2),2,Red);
                for (double Ax:{-H,H})
                {
                    Dot(P(X+K+Ax,Y0+236),9,Deep);
                    Dot(P(X+K+Ax,Y0+236),5,Light);
                    Dot(P(X+K+Ax,Y0+236),2,Ink);
                }
            }
        }

        if (D.bError)
        {
            Label(817,163,TEXT("未能完成试铺"),26,Coral,false,true);
            Label(817,211,TEXT("请检查桥面接点与支撑"),20,Light);
            Label(817,244,TEXT("或按 Tab 更换支撑。"),20,Light);
            Label(565,524,TEXT("当前桥梁保持原样。"),22,Ivory,true);
            return;
        }
        if (!Ready)
        {
            const int32 Num=Query->GetTotalCount();
            Label(817,160,TEXT("正在比较铺法"),23,Light);
            Label(817,219,FString::Printf(TEXT("%d / %d"),Query->GetCompletedCount(),Num),37,Mint,false,true);
            Box(817,274,262,11,Blue,5);
            Box(817,274,262*Query->GetProgress(),11,Mint,5);
            Label(817,335,FString::Printf(TEXT("每隔 %.0f cm 检查一次"),Station),19,Light);
            Label(817,372,TEXT("可随时按 Esc 取消"),19,Light);
            Label(570,508,TEXT("支撑保持不动，逐段试换木桥面和钢桥面。"),23,Ivory,true,true);
            Label(570,562,TEXT("钢材会增加自重，也会改变其他构件的受力。"),20,Light,true);
            return;
        }
        const C PeakColor=R.bUnsupported || !R.bPass?Coral:R.PeakRatio>.95?Sun:Mint;
        Label(817,143,Ok?TEXT("总造价   /   预算"):R.bPass?TEXT("最低通车造价   /   预算"):TEXT("所示造价   /   预算"),19,Light);
        Label(815,194,FString::Printf(TEXT("%d / %d"),R.Cost,M.Budget),35,R.bWithinBudget?Ivory:Coral,false,true);
        const int32 Saved=M.Cost(M.Solution)-R.Cost;
        const FString CostLine=Ok?(Saved>0?FString::Printf(TEXT("比参考方案省 %d 点"),Saved):
            Saved<0?FString::Printf(TEXT("比参考方案多 %d 点"),-Saved):TEXT("与参考方案同价")):
            R.bPass?FString::Printf(TEXT("还差 %d 点"),R.Cost-M.Budget):TEXT("仅预览，无法套用");
        Label(817,236,CostLine,19,Ok?Mint:Coral);
        Box(817,268,276,2,Blue);
        Label(817,304,TEXT("整趟最高负荷"),19,Light);
        Label(815,354,R.bUnsupported?TEXT("支撑悬空"):FString::Printf(TEXT("%.2f%%"),R.PeakRatio*100.),34,PeakColor,false,true);
        Box(817,397,276,10,Blue,5.);
        if (!R.bUnsupported) Box(817,397,276*Sat(R.PeakRatio),10,PeakColor,5.);

        if (Demo)
        {
            Label(38,459,TEXT("只替换第 5 段    /    其余材料、支撑、邮车和侧风不变"),18,Light);
            auto Example=[&](double I,EButton B,const FSpanAdvice& E,const FString& Name)
            {
                const bool Chosen=E.Mask==R.Mask;
                const C Color=E.bPass?Mint:Coral;
                Box(I,485,526,74,Chosen?Color:Over(B)?Teal:Blue,14);
                Label(I+25,521,Name,21,Chosen?Ink:Ivory,false,true);
                Label(I+200,521,FString::Printf(TEXT("%d 点"),E.Cost),22,Chosen?Ink:Ivory,false,true);
                Label(I+321,521,FString::Printf(TEXT("%.2f%%"),100.*E.PeakRatio),22,Chosen?Ink:Color,false,true);
                Label(I+453,521,E.bPass?TEXT("可通车"):TEXT("超载"),18,Chosen?Ink:Color,true,true);
                Hot(B,X+I,Y0+485,526,74);
            };
            Example(36,EButton::DemoWood,D.WoodCase,TEXT("保留木桥面"));
            Example(578,EButton::DemoSteel,D.SteelCase,TEXT("换成钢桥面"));
            if (Ok)
            {
                Label(38,605,TEXT("当前沿用参考支撑。点击钢桥面对比，留意红色标记。"),19,Light);
                Go(EButton::AdviceApply,X+805,Y0+577,299,57,TEXT("回车   套用方案"),Sun);
            }
            else
            {
                Label(38,605,TEXT("多花 7 点换钢，旁边的木梁反而超载了。这套方案无法套用。"),19,Ivory);
                Go(EButton::DemoWood,X+805,Y0+577,299,57,TEXT("V   恢复木桥面"),Mint);
            }
            return;
        }
        if (Ok)
        {
            Label(38,460,D.Set.MatchingCount==1?TEXT("已锁定全部材料，满足预算与通车要求"):FString::Printf(TEXT("%d 种铺法中有 %d 种能在预算内通车"),D.Set.MatchingCount,D.Set.AffordablePassCount),19,Light);
            if (Count>1) Label(814,460,FString::Printf(TEXT("左右键选方案     %d / %d"),D.Index+1,Count),18,Mint);
            const int32 Shown=FMath::Min(Count-D.PageStart(),4);
            const double W=(940.-12.*(Shown-1))/Shown;
            if (Count>1)
            {
                Btn(EButton::AdvicePrev,36,497,50,TEXT("<"));
                Btn(EButton::AdviceNext,1054,497,50,TEXT(">"));
            }
            for (int32 K=0;K<Shown;++K)
            {
                const int32 Index=K+D.PageStart();
                const FSpanAdvice& Item=D.Set.Choices[Index];
                const EButton B=static_cast<EButton>(int32(EButton::Offer0)+K);
                const bool Chosen=Index==D.Index;
                const double I=(Count==1?36.:100.)+K*(W+12.);
                const double Card=Count==1?1068.:W;
                Box(I,486,Card,66,Chosen?Ivory:Over(B)?Teal:Blue,13);
                Label(I+.5*Card,518,Count==1?FString::Printf(TEXT("造价 %d 点    /    还剩 %d 点    /    最高负荷 %.2f%%"),Item.Cost,M.Budget-Item.Cost,Item.PeakRatio*100.):FString::Printf(TEXT("%d 点    %.2f%%"),Item.Cost,Item.PeakRatio*100.),21,Chosen?Ink:Ivory,true,true);
                Hot(B,X+I,Y0+486,Card,66);
            }
            const FString Notice=D.bReference?TEXT("套用会一并换成参考支撑，Z 可撤销。"):TEXT("套用后保留你的支撑，Z 可撤销。");
            Label(38,604,Notice,19,Light);
            if (M.Level==3 && D.bReference && !Locked) Btn(EButton::DemoWood,414,583,148,TEXT("V   换料实验"));
            if (!Locked)
            {
                Btn(EButton::AdviceFreeze,576,583,196,TEXT("P   锁定这套用料"));
            }
            Go(EButton::AdviceApply,X+805,Y0+577,299,57,TEXT("回车   套用方案"),Sun);
        }
        else
        {
            Box(36,465,1068,88,Blue,14);
            const FString Reason=R.bPass?TEXT("有可通车的铺法，但超出预算"):R.bUnsupported?
                TEXT("有悬空支撑，请先接回桥面或桥台"):TEXT("现有限制下没有可通车的铺法");
            Label(61,508,Reason,22,Ivory,false,true);
            Label(777,508,FString::Printf(TEXT("已比较 %d 种铺法"),D.Set.MatchingCount),19,Light);
            Label(38,606,Locked?TEXT("试着放开用料限制，或者切换支撑。"):
                TEXT("返回后可以继续调整支撑，当前桥梁不会改动。"),19,Light);
            if (Locked) Go(EButton::AdviceClear,X+805,Y0+577,299,57,TEXT("A   全部解锁"),Mint);
            else Go(D.bReference?EButton::AdviceOwn:EButton::AdviceReference,X+805,Y0+577,299,57,
                D.bReference?TEXT("Tab   我的支撑"):TEXT("Tab   参考支撑"),Mint);
        }
    }
