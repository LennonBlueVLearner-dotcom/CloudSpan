#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SpanStressComponent.h"
#include "SpanAdvisorComponent.generated.h"

/** A binary choice on one existing member. Connectivity never changes. */
USTRUCT(BlueprintType)
struct SPANADVISOR_API FSpanUpgrade
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") int32 MemberId = -1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") FSpanSection Replacement;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") int32 ExtraCost = 0;
};

USTRUCT(BlueprintType)
struct SPANADVISOR_API FSpanAdvisorQuery
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") TArray<FSpanJoint> Joints;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") TArray<FSpanMember> BaseMembers;
    /** Rest is always evaluated first, in addition to this ordered series. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") TArray<FSpanLoadCase> Cases;
    /** At most twelve distinct member ids. The mask uses ascending member id order. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") TArray<FSpanUpgrade> Options;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") FVector GravityMps2 = FVector(0,0,-9.81);
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") int32 BaseCost = 0;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") int32 Budget = 100;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor",meta=(ClampMin="0.001",ClampMax="1")) double TargetRatio = 1.;
    /** Increment whenever the structure, loads, options, prices or budget change. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") int64 SourceRevision = 0;
    /** Also examine over-budget and dominated designs. Necessary for a complete frontier. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor") bool bExploreAll = false;
};

USTRUCT(BlueprintType)
struct SPANADVISOR_API FSpanAdvice
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") int64 SourceRevision = -1;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") int32 Mask = 0;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") int32 Cost = 0;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") bool bWithinBudget = false;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") bool bPass = false;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") bool bUnsupported = false;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") TArray<int32> UpgradedIds;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") double PeakRatio = 0.;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") int32 CriticalId = -1;
    /** -1 denotes rest. Other indices refer to Query.Cases. */
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") int32 WorstCaseIndex = -1;
};


/** A projection of the complete search using fixed material decisions. */
USTRUCT(BlueprintType)
struct SPANADVISOR_API FSpanAdviceSet
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") int32 MatchingCount = 0;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") int32 PassCount = 0;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") int32 AffordablePassCount = 0;
    /** Cheapest passing design even over budget, or the smallest peak when none can pass.
     *  Check bPass and bWithinBudget before considering a design for actual use. */
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") FSpanAdvice Preview;
    UPROPERTY(BlueprintReadOnly,Category="SpanAdvisor") TArray<FSpanAdvice> Choices;
};

UENUM(BlueprintType)
enum class ESpanSearchState : uint8
{
    Idle, Searching, Ready, Cancelled, Failed
};
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSpanAdvisorEvent, ESpanSearchState, State);

/** Game-thread time slicing. Never applies an edit, modifies the host solver, or spawns geometry. */
UCLASS(ClassGroup=(Construction),meta=(BlueprintSpawnableComponent))
class SPANADVISOR_API USpanAdvisorComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    USpanAdvisorComponent();

    /** With auto advance off, call StepSearch explicitly. Replacing a running request drops it silently. */
    UFUNCTION(BlueprintCallable,Category="SpanAdvisor")
    bool StartSearch(const FSpanAdvisorQuery& Query, bool bAutoAdvance=true);
    /** A work unit is one factorization or one static solve. Time is checked between units. */
    UFUNCTION(BlueprintCallable,Category="SpanAdvisor")
    ESpanSearchState StepSearch(int32 MaxWork=128, double Milliseconds=1.5);
    UFUNCTION(BlueprintCallable,Category="SpanAdvisor") void CancelSearch();
    UFUNCTION(BlueprintPure,Category="SpanAdvisor") ESpanSearchState GetSearchState() const {return Status;}
    UFUNCTION(BlueprintPure,Category="SpanAdvisor") float GetProgress() const;
    UFUNCTION(BlueprintPure,Category="SpanAdvisor") int32 GetCompletedCount() const {return Done;}
    UFUNCTION(BlueprintPure,Category="SpanAdvisor") int32 GetTotalCount() const {return OrderedMasks.Num();}
    UFUNCTION(BlueprintPure,Category="SpanAdvisor") int64 GetWorkDone() const {return WorkDone;}
    UFUNCTION(BlueprintPure,Category="SpanAdvisor") FString GetLastError() const {return LastError;}

    /** Sorted from least cost to least peak, restricted to feasible, affordable nondominated choices.
     *  Cheapest mode returns only the winning choice. */
    UFUNCTION(BlueprintPure,Category="SpanAdvisor") int32 GetChoiceCount() const;
    /** Rebuilds a choice from the private snapshot. Call with the current revision, never a stored one. */
    UFUNCTION(BlueprintCallable,Category="SpanAdvisor")
    bool GetRecommendation(int64 CurrentRevision,int32 ChoiceIndex,FSpanAdvice& Advice,TArray<FSpanMember>& Members) const;
    /** Available for completed full explorations only. Includes unsafe and unaffordable results. */
    UFUNCTION(BlueprintCallable,Category="SpanAdvisor")
    bool GetEvaluations(int64 CurrentRevision,TArray<FSpanAdvice>& Evaluations) const;

    /** Recompute the feasible frontier after pinning individual materials, without a solve.
     *  Requires full exploration. Both arrays contain distinct option member ids, not mask indices. */
    UFUNCTION(BlueprintCallable,Category="SpanAdvisor",meta=(AutoCreateRefTerm="KeepBase,UseReplacement"))
    bool FilterChoices(int64 CurrentRevision,const TArray<int32>& KeepBase,const TArray<int32>& UseReplacement,FSpanAdviceSet& Selection) const;

    /** Raised on StepSearch completion or solver failure. Synchronous validation errors return false.
     *  CancelSearch invalidates Ready results as well. */
    UPROPERTY(BlueprintAssignable,Category="SpanAdvisor") FSpanAdvisorEvent OnSearchFinished;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor",meta=(ClampMin="1",ClampMax="4096")) int32 WorkPerTick = 128;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="SpanAdvisor",meta=(ClampMin="0.05",ClampMax="10")) double TimePerTickMs = 1.5;
protected:
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
    UPROPERTY(Transient) TObjectPtr<USpanStressComponent> Scratch;
    FSpanAdvisorQuery Job;
    FSpanAdvice Active;
    TArray<int32> Indices,OrderedMasks,Costs;
    TArray<FSpanAdvice> Results,Choices;
    ESpanSearchState Status = ESpanSearchState::Idle;
    FString LastError;
    int32 Done=0, NextCase=-2;
    int64 WorkDone=0;
    bool bStepping=false;

    void Assemble(int32 Mask,TArray<FSpanMember>& Members) const;
    bool Fail(const FString& Why);
    void Record();
    void DoUnit();
};
