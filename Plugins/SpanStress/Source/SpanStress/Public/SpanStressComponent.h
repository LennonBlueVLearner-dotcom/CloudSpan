#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SpanStressComponent.generated.h"

/** Poses in world centimetres. Fixed locks all six degrees of freedom. */
USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanJoint
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") int32 Id = -1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") FVector Position = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") bool bFixed = false;
};

/** Game tuning parameters. SI geometry internally, forces in kN. Not a structural design tool. */
USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanSection
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") double MassKgPerM = 65.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") double AxialRigidityKN = 85000.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") double BendingRigidityKNm2 = 4200.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") double TorsionalRigidityKNm2 = 1800.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") double TensionKN = 150.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") double CompressionKN = 120.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") double ShearKN = 70.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") double BendingKNm = 38.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") double TorsionKNm = 28.;
};

USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanMember
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") int32 Id = -1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") int32 A = -1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") int32 B = -1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") FSpanSection Section;
};

/** Either a force at a joint, or a point load at Alpha along a member. */
USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanLoad
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") bool bOnMember = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") int32 Id = -1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") double Alpha = .5;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") FVector ForceKN = FVector(0,0,-1);
};

UENUM(BlueprintType)
enum class ESpanLimit : uint8
{
    None, Tension, Compression, Shear, Bending, Torsion, Detached, Removed
};

USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanJointState
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int32 Id = -1;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") bool bSupported = false;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FVector OffsetCm = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FVector RotationRad = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FVector ReactionKN = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FVector ReactionKNm = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanMemberState
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int32 Id = -1;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") ESpanLimit Limit = ESpanLimit::None;
    /** Ratio > 1 means the worst of five independent game limits has been exceeded. */
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") double Ratio = 0.;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") double PeakAlpha = 0.;
    /** Largest absolute axial load, signed positive in tension. */
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") double AxialKN = 0.;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") double ShearKN = 0.;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") double BendingKNm = 0.;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") double TorsionKNm = 0.;
};

USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanReport
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") bool bValid = false;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") bool bSafe = false;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FString Error;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int64 Revision = -1;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int32 CriticalId = -1;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") double PeakRatio = 0.;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") double MaxJointOffsetCm = 0.;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") TArray<FSpanJointState> Joints;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") TArray<FSpanMemberState> Members;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") TArray<int32> DetachedIds;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") TArray<int32> UnsupportedJointLoads;
};

USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanBreak
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int32 Id = -1;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int32 Wave = 0;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") ESpanLimit Reason = ESpanLimit::None;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") double Ratio = 0.;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") double Alpha = .5;
};

USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanForecast
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int64 BasedOnRevision = -1;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") bool bComplete = false;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FString Error;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") TArray<FSpanBreak> Breaks;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") TArray<int32> DroppedLoadIndices;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FSpanReport Remaining;
};

/** One instant of a traversal. Each case includes only external loads, gravity is already in the frame. */
USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanLoadCase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpanStress") TArray<FSpanLoad> Loads;
};

USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanMemberPeak
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int32 CaseIndex = -1;
    /** Complete state at that member's worst utilization. Forces are from this one case. */
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FSpanMemberState State;
};

/** A counterfactual traversal of the intact structure. Indices refer to the caller's ordered input. */
USTRUCT(BlueprintType)
struct SPANSTRESS_API FSpanEnvelope
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") bool bValid = false;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") bool bAllSafe = false;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FString Error;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int64 Revision = -1;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int32 FirstUnsafeIndex = -1;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") int32 WorstIndex = -1;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FSpanReport FirstUnsafe;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") FSpanReport Worst;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") TArray<double> CaseRatios;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") TArray<int32> CriticalIds;
    UPROPERTY(BlueprintReadOnly, Category="SpanStress") TArray<FSpanMemberPeak> MemberPeaks;
};

struct FSpanModel;

/** Rigid frame gameplay solver. Call on the game thread. No ticking, collision or destruction side effects. */
UCLASS(ClassGroup=(Construction), meta=(BlueprintSpawnableComponent))
class SPANSTRESS_API USpanStressComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    /** Validate and factor once. Failed edits do not mutate the previous structure. */
    UFUNCTION(BlueprintCallable, Category="SpanStress")
    bool SetFrame(const TArray<FSpanJoint>& Joints, const TArray<FSpanMember>& Members, FVector GravityMps2, FString& Error);

    /** Reuses the factorization. Outputs ordered by increasing stable ID. */
    UFUNCTION(BlueprintCallable, Category="SpanStress", meta=(AutoCreateRefTerm="Loads"))
    FSpanReport Evaluate(const TArray<FSpanLoad>& Loads) const;

    /** Reuse one factorization for an ordered series. Ratios after first failure assume nothing has broken. */
    UFUNCTION(BlueprintCallable, Category="SpanStress")
    FSpanEnvelope EvaluateCases(const TArray<FSpanLoadCase>& Cases) const;

    /** RemoveId=-1 tests the current frame. Each wave drops islands or the worst remaining overloaded piece. */
    UFUNCTION(BlueprintCallable, Category="SpanStress", meta=(AutoCreateRefTerm="Loads"))
    FSpanForecast Forecast(int32 RemoveId, const TArray<FSpanLoad>& Loads, int32 MaxWaves=24) const;

    /** Recompute from authoritative inputs. Applies all waves or none and never destroys actors. */
    UFUNCTION(BlueprintCallable, Category="SpanStress", meta=(AutoCreateRefTerm="Loads"))
    bool ApplyFailure(int64 ExpectedRevision, int32 RemoveId, const TArray<FSpanLoad>& Loads, int32 MaxWaves, FSpanForecast& Result);

    UFUNCTION(BlueprintPure, Category="SpanStress") int64 GetRevision() const { return Revision; }
    UFUNCTION(BlueprintPure, Category="SpanStress") TArray<FSpanMember> GetMembers() const;
private:
    TSharedPtr<FSpanModel> Model;
    int64 Revision = 0;
    FSpanForecast Simulate(int32 RemoveId, const TArray<FSpanLoad>& Loads, int32 MaxWaves, TSharedPtr<FSpanModel>& Final) const;
};
