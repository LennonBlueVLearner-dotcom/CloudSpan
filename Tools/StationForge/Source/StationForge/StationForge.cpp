#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "SpanWalkway.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextRenderActor.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "InputKeyEventArgs.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

/** Runs only inside the generator's -game test. The distributable station has no project module. */
class FStationForge : public FDefaultGameModuleImpl
{
    int32 Frame=0,Count=0;
    FString Folder, Rows=TEXT("frame,x_cm,y_cm,z_cm,contact,braced,weak,broken,alarm,box_a,box_b,readout_a,readout_b\n");
    bool bBad=false;
    TMap<FString,TWeakObjectPtr<AActor>> Marked;
    TWeakObjectPtr<ASpanWalkway> BridgeA,BridgeB;
    TArray<FString> Screens;
    void Verify(bool Pass,const FString& What)
    {
        ++Count;
        if (!Pass) {bBad=true;UE_LOG(LogTemp,Error,TEXT("STATION_FAIL %d %s"),Frame,*What);}
        else {UE_LOG(LogTemp,Display,TEXT("STATION_CHECK %d %s"),Frame,*What);}
    }
    void Close()
    {
        Verify(FFileHelper::SaveStringToFile(Rows,*(Folder/TEXT("Station.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM),TEXT("write trace"));
        for (const FString& File : Screens) Verify(IFileManager::Get().FileSize(*File)>2048,FPaths::GetBaseFilename(File));
        if (!bBad) { UE_LOG(LogTemp,Display,TEXT("STATION_PASS %d"),Count); }
        FPlatformMisc::RequestExitWithStatus(false,bBad?1:0);
    }
    void Tick(UWorld* World,ELevelTick TickType,float Dt)
    {
        if (!World || !World->IsGameWorld() || !World->HasBegunPlay() || Frame>828) return;
        auto* PC=World->GetFirstPlayerController();
        if (!PC) return;
        ++Frame;
        if (Frame==1)
        {
            for (TActorIterator<AActor> It(World);It;++It)
            {
                if (ASpanWalkway* B=Cast<ASpanWalkway>(*It)) (B->bBraces?BridgeA:BridgeB)=B;
                for (const auto& Tag : It->Tags) Marked.Add(Tag.ToString(),*It);
            }
        }
        if (Frame<6) return;
        auto* Pawn=PC->GetCharacter();
        if (Frame==6)
        {
            Verify(BridgeA.IsValid() && BridgeB.IsValid(),TEXT("two placed Blueprint bridges"));
            Verify(Pawn && Pawn->GetClass()->GetName()==TEXT("BP_LoadCart_C"),TEXT("possessed Blueprint cart"));
            Verify(PC->GetHUD() && PC->GetHUD()->GetClass()->GetName()==TEXT("BP_StationHUD_C"),TEXT("Blueprint HUD"));
            for (auto* Tag:{TEXT("Cargo_BP_PostBridge"),TEXT("Cargo_BP_FrailBridge"),TEXT("Meter_BP_PostBridge"),TEXT("Meter_BP_FrailBridge"),TEXT("Overload")})
                Verify(Marked.FindRef(Tag).IsValid(),Tag);
            if (bBad) {Frame=829;Close();return;}
        }
        if (!Pawn || !BridgeA.IsValid() || !BridgeB.IsValid()) {Verify(false,TEXT("missing active actors")); Frame=829;Close();return;}
        auto Key=[&](FKey Button,int32 Start,int32 Duration=1)
        {
            if (Frame!=Start && Frame!=Start+Duration) return;
            FInputKeyEventArgs Args;
            Args.Key=Button;
            Args.Event=Frame==Start?IE_Pressed:IE_Released;
            Args.AmountDepressed=Frame==Start?1.f:0.f;
            Args.InputDevice=FInputDeviceId::CreateFromInternalId(0);
            Args.Viewport=World->GetGameViewport()->Viewport;
            PC->InputKey(Args);
        };
        Key(EKeys::C,47,34);Key(EKeys::C,316,94);Key(EKeys::T,45);Key(EKeys::T,65);Key(EKeys::Y,85);Key(EKeys::R,105);
        Key(EKeys::D,120,330);Key(EKeys::SpaceBar,230,6);
        Key(EKeys::R,475);Key(EKeys::W,490,88);Key(EKeys::D,590,186);Key(EKeys::R,800);
        auto Visible=[&](const TCHAR* Name){return !Marked[Name]->IsHidden();};
        auto Meter=[&](const TCHAR* Id)
        {
            const auto* M=CastChecked<ATextRenderActor>(Marked[Id].Get())->GetTextRender();
            return M->Text.ToString().Replace(TEXT(","),TEXT("."));
        };
        const FVector Loc=Pawn->GetActorLocation();
        const bool A=Visible(TEXT("Cargo_BP_PostBridge")),B=Visible(TEXT("Cargo_BP_FrailBridge")),Alarm=Visible(TEXT("Overload"));
        const FString Left=Meter(TEXT("Meter_BP_PostBridge")),Right=Meter(TEXT("Meter_BP_FrailBridge"));
        Rows+=FString::Printf(TEXT("%d,%.2f,%.2f,%.2f,%d,%.9f,%.9f,%d,%d,%d,%d,%s,%s\n"),
            Frame,Loc.X,Loc.Y,Loc.Z,BridgeA->GroundedCharacters+BridgeB->GroundedCharacters,
            BridgeA->LastReport.PeakRatio,BridgeB->LastReport.PeakRatio,int(BridgeB->bBroken),Alarm,A,B,*Left,*Right);
        if (Frame==36)
        {
            Verify(FMath::IsNearlyEqual(Pawn->GetCharacterMovement()->Mass,100.f),TEXT("100 kg"));
            Verify(Left==TEXT("6.7") && Right==TEXT("91.7"),TEXT("both meters show self weight"));
            Verify(!A && !B && !Alarm,TEXT("no initial cargo or alarm"));
        }
        if (Frame==343 || Frame==61) Verify(PC->GetViewTarget()!=Pawn,TEXT("hold C to inspect both spans"));
        if (Frame==444) Verify(PC->GetViewTarget()==Pawn,TEXT("release C to follow"));
        if (Frame==61 || Frame==80)
        {
            Verify(A && !B && Alarm && BridgeB->bBroken,TEXT("set cargo and automatic break events"));
            Verify(Left==TEXT("8.7") && Right==TEXT("106.0"),TEXT("two meter readings after load"));
            Verify(FMath::Abs(BridgeA->LastReport.PeakRatio-.08663261)<1.e-6,TEXT("no stacking on repeat"));
        }
        if (Frame==99) Verify(!A && !B && Alarm && Left==TEXT("6.7") && BridgeB->bBroken,TEXT("unload without repairing"));
        if (Frame==117 || Frame==822)
        {
            Verify(!A && !B && !Alarm && !BridgeB->bBroken && Left==TEXT("6.7") && Right==TEXT("91.7"),TEXT("repair button clears alarm"));
            Verify(FMath::Abs(Loc.X+1240)<2. && FMath::Abs(Loc.Y-335)<2.,TEXT("return to start"));
        }
        if (Frame==218) Verify(Loc.X>-650 && BridgeA->GroundedCharacters==1,TEXT("cart on braced bridge"));
        if (Frame==248) Verify(Loc.Z>128. && BridgeA->GroundedCharacters==0,TEXT("airborne removes the load"));
        if (Frame==306) Verify(BridgeA->GroundedCharacters==1,TEXT("landing restores contact"));
        if (Frame==464) Verify(Loc.X>1000. && !BridgeA->bBroken,TEXT("safe crossing"));
        if (Frame==586) Verify(FMath::Abs(Loc.Y+335)<55.,TEXT("second lane reached"));
        if (Frame==787) Verify(Alarm && BridgeB->bBroken && Loc.Z< -200.,TEXT("cart breaks weak span and falls"));
        auto Capture=[&](int At,const TCHAR* Name)
        {
            if (Frame!=At) return;
            const FString File=Folder/(FString(Name)+TEXT(".png"));
            FScreenshotRequest::RequestScreenshot(File,false,false,false);
            Screens.Add(File);
        };
        Capture(37,TEXT("Start"));Capture(62,TEXT("Cargo"));Capture(218,TEXT("Contact"));
        Capture(249,TEXT("Jump"));Capture(302,TEXT("Midpoint"));Capture(351,TEXT("Overview"));Capture(456,TEXT("Delivery"));
        Capture(584,TEXT("Weak"));Capture(710,TEXT("Fall"));Capture(826,TEXT("Repair"));
        if (Frame==828) Close();
    }
public:
    virtual void StartupModule() override
    {
        if (!FParse::Param(FCommandLine::Get(),TEXT("StationCheck"))) return;
        if (!FParse::Value(FCommandLine::Get(),TEXT("StationOut="),Folder)) return;
        IFileManager::Get().MakeDirectory(*Folder,true);
        FWorldDelegates::OnWorldPostActorTick.AddRaw(this,&FStationForge::Tick);
    }
    virtual void ShutdownModule() override
    {
        FWorldDelegates::OnWorldPostActorTick.RemoveAll(this);
    }
};
IMPLEMENT_PRIMARY_GAME_MODULE(FStationForge, StationForge, "StationForge");
