#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpanStressComponent.h"
#include "SpanWalkway.generated.h"

class ACharacter;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UTwinLatchComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FSpanWalkwayOverload, int32, FirstMemberId, double, Ratio);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSpanWalkwayBreak, const FSpanForecast&, Failure);

/**
 * Standalone example. Place on a landing and drag EndLocalCm to the opposite bank.
 * Single-player, non-moving supports. Rebuild after a transform or geometry change.
 */
UCLASS(Blueprintable, ClassGroup=(Construction))
class SPANWALKWAY_API ASpanWalkway : public AActor
{
    GENERATED_BODY()
public:
    ASpanWalkway();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    /** Both endpoints are at the top of the walking surface. Use unit actor scale. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Geometry", meta=(MakeEditWidget=true))
    FVector EndLocalCm=FVector(1600,0,0);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Geometry", meta=(ClampMin="2",ClampMax="24"))
    int32 Bays=4;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Geometry", meta=(ClampMin="50",ClampMax="1500"))
    double WidthCm=280.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Geometry", meta=(ClampMin="5",ClampMax="150"))
    double ThicknessCm=30.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Geometry")
    bool bBraces=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Geometry", meta=(ClampMin="30",ClampMax="3000"))
    double BraceDropCm=340.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Strength") FSpanSection DeckSection;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Strength") FSpanSection BraceSection;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Look") TObjectPtr<UMaterialInterface> DeckMaterial;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Look") TObjectPtr<UMaterialInterface> BraceMaterial;
    /** Only characters based on this deck count. Register non-player characters explicitly. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Load") bool bCountPlayers=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Load", meta=(ClampMin="0",ClampMax="500"))
    double CharacterMassScale=1.;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Walkway|Load") bool bBreakOnOverload=true;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Walkway") TObjectPtr<UInstancedStaticMeshComponent> Deck;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Walkway") TObjectPtr<UInstancedStaticMeshComponent> Struts;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Walkway") TObjectPtr<UTwinLatchComponent> Latch;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Walkway") TObjectPtr<USpanStressComponent> Stress;
    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Walkway|Status") bool bReady=false;
    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Walkway|Status") bool bBroken=false;
    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Walkway|Status") int32 GroundedCharacters=0;
    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Walkway|Status") FString LastError;
    /** Intact structure at the last sample, before any destructive change. */
    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Walkway|Status") FSpanReport LastReport;
    UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Walkway|Status") FSpanForecast LastFailure;
    UPROPERTY(BlueprintAssignable, Category="Walkway|Events") FSpanWalkwayOverload OnOverload;
    UPROPERTY(BlueprintAssignable, Category="Walkway|Events") FSpanWalkwayBreak OnBreak;

    /** Rebuild all physical spans and both registries. Clears cargo and failure state. */
    UFUNCTION(BlueprintCallable, Category="Walkway") bool RebuildWalkway();
    /** Optional per-character tracking, useful for AI. A player is never counted twice. */
    UFUNCTION(BlueprintCallable, Category="Walkway") void TrackCharacter(ACharacter* Character, bool bTrack=true);
    /** Upsert a vertical point load for a cart, crate or equipment. Rejected positions remove stale cargo. */
    UFUNCTION(BlueprintCallable, Category="Walkway") bool SetCargo(FName CargoId, FVector WorldPoint, double MassKg);
    UFUNCTION(BlueprintCallable, Category="Walkway") bool RemoveCargo(FName CargoId);
    /** Simulate a cargo on its own, with self-weight, without disturbing the bridge or current loads. */
    UFUNCTION(BlueprintCallable, Category="Walkway") FSpanReport PreviewCargo(FVector WorldPoint, double MassKg) const;
    /** Sample all current loads immediately. Normally scheduled in PostPhysics. */
    UFUNCTION(BlueprintCallable, Category="Walkway") void SampleNow();
private:
    FVector StartWorld=FVector::ZeroVector, Axis=FVector::ForwardVector, Across=FVector::RightVector;
    double Length=0., BuiltWidth=0.;
    int32 BuiltBays=0;
    TArray<int32> StrutIds;
    TArray<TWeakObjectPtr<ACharacter>> Watched;
    TMap<FName,FSpanLoad> Cargo;
    bool bWarned=false,bSampling=false;
    bool MakeLoad(FVector Point,double Mass,FSpanLoad& Out) const;
};
