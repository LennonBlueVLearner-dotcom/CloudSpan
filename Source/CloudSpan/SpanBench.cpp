#include "SpanMode.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace Ridge
{
bool RunBench(ASpanMode& Mode)
{
    FString Rows=TEXT("operation,joints,members,iterations,p50_us,p95_us,p99_us,worst_us\n");
    double Sink=0.;
    auto Time=[&](const TCHAR* Label,int32 J,int32 M,int32 Samples,auto&& Fn)
    {
        for (int32 K=0;K<32;++K) Sink+=Fn(K);
        TArray<double> Times;
        Times.Reserve(Samples);
        for (int32 I=0;I<Samples;++I)
        {
            const double T0=FPlatformTime::Seconds();
            Sink+=Fn(I);
            Times.Add((FPlatformTime::Seconds()-T0)*1.e6);
        }
        Times.Sort();
        const FString Line=FString::Printf(TEXT("%s,%d,%d,%d,%.3f,%.3f,%.3f,%.3f"),Label,J,M,Samples,
            Times[Samples/2],Times[Samples*95/100],Times[Samples*99/100],Times.Last());
        Rows+=Line+TEXT("\n");
        UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_TIME %s"),*Line);
    };
    FRoute Map;Map.Init(3);
    FPlan Plan=Map.Solution;
    auto* S=Mode.Bridge.Get();
    if (!Map.Configure(S,Plan) || !S->Evaluate({}).bSafe) return false;
    Time(TEXT("route_scan"),Map.Joints.Num(),Plan.Num(),120,[&](int32){return Map.Survey(S,Plan).Peak;});
    Time(TEXT("route_load"),Map.Joints.Num(),Plan.Num(),2000,[&](int32 I){return S->Evaluate(Map.Loads(I%3000-1500.)).PeakRatio;});
    Time(TEXT("route_remove"),Map.Joints.Num(),Plan.Num(),320,[&](int32 I){return S->Forecast(Plan[I%Plan.Num()].Id(),{}).Breaks.Num();});
    for (int32 Count:{16,64,192,384})
    {
        TArray<FSpanJoint> Nodes;
        TArray<FSpanMember> Members;
        for (int32 I=0;I<Count;++I)
        {
            FSpanJoint J;J.Id=I;J.Position=V((I/2)*320,(I%2)*40.,(I%2)*-320.);J.bFixed=I%32<2;
            Nodes.Add(J);
            for (int32 Span:{1,2})
            {
                if (I<Span) continue;
                FSpanMember M; M.A=I-Span;M.B=I;M.Id=Members.Num();
                Members.Add(M);
            }
        }
        FString Error;
        if (!S->SetFrame(Nodes,Members,Down(),Error)) return false;
        Time(TEXT("frame_factor"),Count,Members.Num(),Count>128?80:250,[&](int32){return S->SetFrame(Nodes,Members,Down(),Error)?1.:0.;});
        Time(TEXT("frame_load"),Count,Members.Num(),Count>128?420:1200,[&](int32 I)
        {
            FSpanLoad L; L.Id=I%Members.Num(); L.bOnMember=true; L.Alpha=(I%100)*.01; L.ForceKN=V(0,1,-17);
            return S->Evaluate({L}).PeakRatio;
        });
    }
    for (int32 Count:{32,256,2048,8192})
    {
        TArray<FTLScreenPoint> Points;
        for (int32 I=0;I<Count;++I)
        {
            FTLScreenPoint Pt;Pt.Id=I;Pt.Pixel=P((I*97)%1600,(I*43)%900);
            Points.Add(Pt);
        }
        Time(TEXT("screen_pick"),Count,0,2000,[&](int32 I){return UTwinLatchComponent::Pick(Points,P(I%1600,455),3,{});});
    }
    UE_LOG(LogTemp,Display,TEXT("CLOUDSPAN_TIMING_SUM %.3f"),Sink);
    return FMath::IsFinite(Sink) && FFileHelper::SaveStringToFile(Rows,*(Mode.Out/TEXT("Benchmark.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
} // namespace Ridge
