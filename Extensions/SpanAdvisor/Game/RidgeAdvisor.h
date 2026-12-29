#pragma once
#include "RidgeRoute.h"
#include "SpanAdvisorComponent.h"

class ASpanMode;

namespace Ridge
{

struct FAdviceDesk
{
    bool bOpen=false,bReference=false,bSorted=false,bError=false;
    int32 Level=-1,Index=0,Timber=0,Steel=0,ValidCount=0;
    int64 Bridge=-1, Latch=-1,Token=0;
    FPlan Snapshot;
    FSpanAdviceSet Set;
    FSpanAdvice WoodCase,SteelCase;
    const FSpanAdvice& Selected() const {return Set.Choices.IsValidIndex(Index)?Set.Choices[Index]:Set.Preview;}
    bool CanUse() const {return bSorted && !bError && Set.Choices.IsValidIndex(Index);}
    int32 PageStart() const {return (Index/4)*4;}
    int32 Exam=0,Frame=0;
};

bool RunAdvisorAudit(ASpanMode& Host);
FPlan AdvisorPlan(const FRoute& Route,const FPlan& Supports,int32 Mask);
FSpanAdvisorQuery AdvisorQuery(const FRoute& Route,const FPlan& Supports,int64 Revision);
}
