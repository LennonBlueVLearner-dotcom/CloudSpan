#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "StationGraphLibrary.generated.h"

/** Editor generator only. Neither this class nor the generator module belongs to the example game. */
UCLASS()
class STATIONFORGE_API UStationGraphLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Authoring")
    static bool MakeStationClasses();
    UFUNCTION(BlueprintCallable, Category="Authoring")
    static bool WireStation(AActor* Strong, AActor* Weak, AActor* CrateA, AActor* CrateB,
                            AActor* MeterA, AActor* MeterB, AActor* Alarm, AActor* Overview);
};
