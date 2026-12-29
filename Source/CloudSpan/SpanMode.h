#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "RidgeRoute.h"
#include "GameFramework/SaveGame.h"
#include "SpanMode.generated.h"

class ACameraActor;
class UProceduralMeshComponent;
namespace Ridge { struct FSession; }

UCLASS()
class UCloudSpanSave : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY(SaveGame) int32 Version=1;
    UPROPERTY(SaveGame) int32 Level=0;
    UPROPERTY(SaveGame) bool bMuted=false;
    UPROPERTY(SaveGame) TArray<FString> Plans;
    UPROPERTY(SaveGame) TArray<int32> Best;
};

UCLASS()
class ASpanMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ASpanMode();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    void Finish(bool bOK);
    void WalkTest();
    UFUNCTION() void ObserveOverload(int32 MemberId,double Ratio);
    UFUNCTION() void ObserveBreak(const FSpanForecast& Failure);
    UPROPERTY() TObjectPtr<class ASpanWalkway> Walkway;
    UPROPERTY() TObjectPtr<class ACharacter> Walker;
    UPROPERTY() TSubclassOf<ASpanWalkway> StrongBridge;
    UPROPERTY() TSubclassOf<ASpanWalkway> WeakBridge;
    int32 Warnings=0,BreakEvents=0,WalkCount=0;
    FString WalkChecks,WalkTrace;
    bool bWalkError=false;
    UPROPERTY() TObjectPtr<UTwinLatchComponent> Latch;
    UPROPERTY() TObjectPtr<USpanStressComponent> Bridge;
    UPROPERTY() TObjectPtr<USpanStressComponent> Preview;
    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Backdrop;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Scenery;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Moving;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Structure;
    UPROPERTY() TObjectPtr<UCloudSpanSave> Progress;
    UPROPERTY() TArray<TObjectPtr<class USoundBase>> Sounds;
    UPROPERTY() TObjectPtr<class UAudioComponent> Breeze;
    TSharedPtr<Ridge::FSession> Session;
    FString Run, Out;
    int32 Frame=0;
};

UCLASS()
class ASpanHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

namespace Ridge
{
bool RunSuite(ASpanMode& Mode);
bool RunBench(ASpanMode& Mode);
}
