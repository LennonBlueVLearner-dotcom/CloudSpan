#include "RidgeAdvisor.h"

namespace Ridge
{
FPlan AdvisorPlan(const FRoute& Route,const FPlan& Supports,int32 Mask)
{
    FPlan Plan;
    for (int32 I=0;I<Route.N;++I) Plan.Emplace(I,I+1,(Mask&(1<<I))?Girder:Deck);
    for (const FPiece& Piece : Supports) if (Piece.Tool==Brace) Plan.Add(Piece);
    return Plan;
}

FSpanAdvisorQuery AdvisorQuery(const FRoute& Route,const FPlan& Supports,int64 Revision)
{
    FSpanAdvisorQuery Query;
    Query.SourceRevision=Revision;
    Query.Joints=Route.Joints;
    Query.GravityMps2=Down();
    Query.bExploreAll=true;
    Query.Budget=Route.Budget;
    const FPlan Base=AdvisorPlan(Route,Supports,0);
    Query.BaseCost=Route.Cost(Base);
    for (const FPiece& P0 : Base)
    {
        Query.BaseMembers.Add(Route.Member(P0));
        if (P0.Tool!=Deck) continue;
        const FPiece Steel(P0.A,P0.B,Girder);
        FSpanUpgrade& Option=Query.Options.Emplace_GetRef();
        Option.MemberId=Steel.Id();
        Option.Replacement=Route.Member(Steel).Section;
        Option.ExtraCost=Route.Price(Steel)-Route.Price(P0);
    }
    for (int32 I=1;I<=Route.EndStep();++I)
    {
        const double X=Route.XAt(I);
        if (FMath::Abs(X)<=Route.Half()+Axle) Query.Cases.Emplace_GetRef().Loads=Route.Loads(X);
    }
    return Query;
}
}
