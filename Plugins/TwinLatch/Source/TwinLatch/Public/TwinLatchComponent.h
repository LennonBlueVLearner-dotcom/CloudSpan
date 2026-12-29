#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "TwinLatchComponent.generated.h"

class APlayerController;
class USceneComponent;

/** Stable game ID. Supply socket poses in world centimetres. Out = allowed leaving direction. */
USTRUCT(BlueprintType)
struct TWINLATCH_API FTLAnchor
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") int32 Id = -1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") FVector Position = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") FVector Up = FVector::UpVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") FVector Out = FVector::ForwardVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch", meta=(ClampMin="1")) int32 Accepts = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch", meta=(ClampMin="1")) int32 Capacity = 1;
    /** -1 allows all directions. Zero allows the outward hemisphere. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch", meta=(ClampMin="-1",ClampMax="1")) double MinFacingCos = -1.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") bool bEnabled = true;
};

/** Stretch one local principal axis (either sign) or scale uniformly for an arbitrary socket pair. */
USTRUCT(BlueprintType)
struct TWINLATCH_API FTLPart
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") FVector LocalA = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") FVector LocalB = FVector(100,0,0);
    /** In uniform mode the cross section scales with the length. Leave off for poles, ladders and beams. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") bool bUniformScale = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") FVector LocalUp = FVector::UpVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") double MinScale = 1.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") double MaxScale = 1.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") double RollDegrees = 0.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") int32 TypeMask = 1;
    /** Use these world-space half sizes for an oriented box between the endpoints. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") bool bCheckClearance = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") double HalfWidthCm = 8.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") double HalfHeightCm = 8.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") double EndInsetCm = 2.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") TEnumAsByte<ECollisionChannel> Channel = ECC_Visibility;
};

UENUM(BlueprintType)
enum class ETLReason : uint8
{
    Ok, BadInput, Missing, Disabled, TypeMismatch, Occupied, Duplicate,
    Direction, Length, Obstructed, Outdated, BadId
};

USTRUCT(BlueprintType)
struct TWINLATCH_API FTLFit
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="TwinLatch") ETLReason Reason = ETLReason::BadInput;
    UPROPERTY(BlueprintReadOnly, Category="TwinLatch") FTransform Transform = FTransform::Identity;
    UPROPERTY(BlueprintReadOnly, Category="TwinLatch") int32 A = -1;
    UPROPERTY(BlueprintReadOnly, Category="TwinLatch") int32 B = -1;
    UPROPERTY(BlueprintReadOnly, Category="TwinLatch") int64 Revision = -1;
    UPROPERTY(BlueprintReadOnly, Category="TwinLatch") double LengthCm = 0.;
    bool IsValid() const { return Reason == ETLReason::Ok; }
};

USTRUCT(BlueprintType)
struct TWINLATCH_API FTLLink
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") int32 Id = -1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") int32 A = -1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") int32 B = -1;
};

USTRUCT(BlueprintType)
struct TWINLATCH_API FTLScreenPoint
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") int32 Id = -1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") FVector2D Pixel = FVector2D::ZeroVector;
    /** Camera distance in cm, for exact 2D ties. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") double Depth = 0.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") bool bAvailable = true;
};

USTRUCT(BlueprintType)
struct TWINLATCH_API FTLPickRules
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") double RadiusPx = 36.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") double ExitPx = 46.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") double SwitchMarginPx = 7.;
    /** Positive values select the next eligible candidate, wrapping at the end. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="TwinLatch") int32 Cycle = 0;
};

/** No ticking or hidden singleton. One registry per build area or construction owner. */
UCLASS(ClassGroup=(Construction), meta=(BlueprintSpawnableComponent))
class TWINLATCH_API UTwinLatchComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    /** Atomically restore a trusted game snapshot. A rejected snapshot leaves all state intact. */
    UFUNCTION(BlueprintCallable, Category="TwinLatch")
    bool Restore(const TArray<FTLAnchor>& Points, const TArray<FTLLink>& Links);

    UFUNCTION(BlueprintPure, Category="TwinLatch")
    static bool ReadSocket(USceneComponent* Component, FName SocketName, int32 StableId, FTLAnchor& OutPoint);

    /** Read both endpoints in component space, independent of the current preview pose. */
    UFUNCTION(BlueprintPure, Category="TwinLatch")
    static bool ReadPartSockets(USceneComponent* Component, FName SocketA, FName SocketB, const FTLPart& Settings, FTLPart& OutPart);

    /** Choose from projected points. Returns -1 when nothing is close enough. */
    UFUNCTION(BlueprintPure, Category="TwinLatch")
    static int32 Pick(const TArray<FTLScreenPoint>& Points, FVector2D Cursor, int32 Previous, FTLPickRules Rules);

    /** Projects enabled, compatible, non-full points. Empty AllowList means all. StartId=-1 picks a first end. */
    UFUNCTION(BlueprintCallable, Category="TwinLatch", meta=(AutoCreateRefTerm="AllowList,Ignore"))
    int32 PickWorld(APlayerController* Player, FVector2D Cursor, int32 Previous, FTLPickRules Rules,
        const FTLPart& Part, int32 StartId, const TArray<int32>& AllowList, bool bRequireLineOfSight,
        const TArray<AActor*>& Ignore) const;

    /** Solve both sockets without changing the registry. Ignore the preview actor when checking collision. */
    UFUNCTION(BlueprintCallable, Category="TwinLatch", meta=(AutoCreateRefTerm="Ignore"))
    FTLFit Preview(int32 A, int32 B, const FTLPart& Part, const TArray<AActor*>& Ignore) const;

    /** Re-evaluates geometry and collision. Commit never trusts the preview transform. */
    UFUNCTION(BlueprintCallable, Category="TwinLatch", meta=(AutoCreateRefTerm="Ignore"))
    FTLFit Commit(int32 LinkId, const FTLFit& Proposal, const FTLPart& Part, const TArray<AActor*>& Ignore);

    UFUNCTION(BlueprintCallable, Category="TwinLatch") bool Release(int32 LinkId);
    UFUNCTION(BlueprintPure, Category="TwinLatch") int64 GetRevision() const { return Revision; }
    UFUNCTION(BlueprintPure, Category="TwinLatch") int32 FreeSlots(int32 Id) const;
    UFUNCTION(BlueprintPure, Category="TwinLatch") TArray<FTLLink> GetLinks() const;
private:
    TMap<int32, FTLAnchor> Anchors;
    TMap<int32, FTLLink> Occupied;
    TMap<int32, int32> Used;
    TSet<uint64> Edges;
    int64 Revision = 0;
};
