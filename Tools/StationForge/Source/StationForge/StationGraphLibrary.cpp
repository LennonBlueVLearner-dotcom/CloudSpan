#include "StationGraphLibrary.h"

#include "SpanWalkway.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/Level.h"
#include "Engine/LevelScriptBlueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextRenderActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "InputCoreTypes.h"
#include "K2Node_ActorBoundEvent.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_InputKey.h"
#include "K2Node_Literal.h"
#include "K2Node_VariableGet.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/KismetTextLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

namespace Station
{
using Math=UKismetMathLibrary;
using Lib=UGameplayStatics;
using Pin=UEdGraphPin;
using Node=UEdGraphNode;
using V=FVector;
using K=UEdGraphSchema_K2;
static bool OK=true;
static void Require(bool Cond,const FString& Why)
{
    if (!Cond)
    {
        OK=false;
        UE_LOG(LogTemp, Error, TEXT("STATION_GRAPH %s"),*Why);
    }
}
static UBlueprint* Blueprint(const TCHAR* Name,UClass* Parent)
{
    const FString Path=FString(TEXT("/Game/SpanStation/"))+Name;
    UPackage* Pkg=CreatePackage(*Path);
    auto* BP=FKismetEditorUtilities::CreateBlueprint(Parent,Pkg,FName(Name),BPTYPE_Normal,FName(TEXT("StationForge")));
    Require(BP!=nullptr,Path);
    if (BP) FAssetRegistryModule::AssetCreated(BP);
    return BP;
}

static bool Compile(UBlueprint* BP)
{
    if (!OK) return false;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FKismetEditorUtilities::CompileBlueprint(BP);
    Require(BP->Status==BS_UpToDate && BP->GeneratedClass, FString::Printf(TEXT("Compile status %d: %s"),int32(BP->Status),*BP->GetName()));
    return OK;
}

static bool Save(UBlueprint* BP)
{
    if (!OK) return false;
    UPackage* Pkg=BP->GetOutermost();
    Pkg->MarkPackageDirty();
    const FString Path=FPackageName::LongPackageNameToFilename(Pkg->GetName(),FPackageName::GetAssetPackageExtension());
    FSavePackageArgs Opts;
    Opts.TopLevelFlags=RF_Public|RF_Standalone;
    const bool Saved=UPackage::SavePackage(Pkg,BP,*Path,Opts);
    UE_LOG(LogTemp,Display,TEXT("STATION_BP %s saved=%d"),*BP->GetName(),int(Saved));
    return Saved;
}

struct Board
{
    UBlueprint* BP;
    UEdGraph* G;
    const UEdGraphSchema_K2* Schema=GetDefault<UEdGraphSchema_K2>();
    explicit Board(UBlueprint* Blueprint):BP(Blueprint),G(FBlueprintEditorUtils::FindEventGraph(Blueprint))
    {
        if(!G && Blueprint->UbergraphPages.Num()) G=Blueprint->UbergraphPages[0];
        Require(G!=nullptr, BP->GetName()+TEXT(" event graph missing"));
        if (!G) return;
        // Only generate into newly created assets. Remove the unused disabled event placeholders.
        const auto Nodes=G->Nodes;
        for (auto& N:Nodes)
            if (N && N->IsA<UK2Node_Event>() && N->GetDesiredEnabledState()!=ENodeEnabledState::Enabled)
                FBlueprintEditorUtils::RemoveNode(BP,N,true);
    }

    template<class T,class Setup> T* Place(int X,int Y,Setup F)
    {
        FGraphNodeCreator<T> Creator(*G);
        T* N=Creator.CreateNode();
        N->NodePosX=X; N->NodePosY=Y;
        F(N);
        Creator.Finalize();
        return N;
    }
    void Label(int X,int Y,int W,int H,const TCHAR* Title,FLinearColor Color=FLinearColor(.028f,.225f,.213f))
    {
        Place<UEdGraphNode_Comment>(X,Y,[&](auto* N)
        {
            N->NodeWidth=W; N->NodeHeight=H; N->NodeComment=Title;
            N->FontSize=20;N->CommentColor=Color;N->bCommentBubbleVisible=false;
        });
    }
    Pin* Find(Node* N,FName Name,EEdGraphPinDirection Direction=EGPD_MAX)
    {
        if (!N) return nullptr;
        Pin* P=N->FindPin(Name,Direction);
        if (!P)
        {
            FString Names;
            for (auto* V0:N->Pins) Names+=TEXT(" ")+V0->PinName.ToString();
            Require(false,N->GetName()+TEXT(" missing ")+Name.ToString()+TEXT(", available")+Names);
        }
        return P;
    }
    void Set(Node* N,FName Name,const FString& Value)
    {
        if (Pin* P=Find(N,Name,EGPD_Input))
        {
            Schema->TrySetDefaultValue(*P,Value);
        }
    }
    void Wire(Pin* A,Pin* B)
    {
        if (!A || !B) {Require(false,TEXT("Empty connection")); return;}
        Require(Schema->TryCreateConnection(A,B),A->GetOwningNode()->GetName()+TEXT(".")+A->PinName.ToString()+
            TEXT(" -> ")+B->GetOwningNode()->GetName()+TEXT(".")+B->PinName.ToString());
    }
    Pin* Val(Node* N){return Find(N,K::PN_ReturnValue,EGPD_Output);}
    Pin* Then(Node* N){return Find(N,K::PN_Then,EGPD_Output);}
    Pin* Exec(Node* N){return Find(N,K::PN_Execute,EGPD_Input);}
    void Target(Node* N,Pin* Self){if (Self) Wire(Self,Find(N,K::PN_Self,EGPD_Input));}
    template<class T> UK2Node_CallFunction* Call(FName Name,int X,int Y,Pin* Self=nullptr,Pin* Previous=nullptr)
    {
        UFunction* Function=T::StaticClass()->FindFunctionByName(Name);
        Require(Function!=nullptr,T::StaticClass()->GetName()+TEXT(".")+Name.ToString()+TEXT(" not found"));
        if (!Function) return nullptr;
        auto* Fn=Place<UK2Node_CallFunction>(X,Y,[&](auto* F){F->SetFromFunction(Function);});
        Target(Fn,Self);
        if (Previous) Wire(Previous,Exec(Fn));
        return Fn;
    }
    Pin* Actor(AActor* Obj,int X,int Y)
    {
        auto* N=Place<UK2Node_Literal>(X,Y,[](auto*){});
        N->SetObjectRef(Obj);
        return N->GetValuePin();
    }
    Pin* Get(UClass* Type,FName Property,Pin* Owner,int X,int Y)
    {
        auto* N=Place<UK2Node_VariableGet>(X,Y,[&](auto* V0){V0->VariableReference.SetExternalMember(Property,Type);});
        Target(N,Owner);
        return Find(N,Property,EGPD_Output);
    }
    Pin* When(UClass* Type,FName Name,int X,int Y)
    {
        auto* N=FBlueprintEditorUtils::FindOverrideForFunction(BP,Type,Name);
        if (!N) N=Place<UK2Node_Event>(X,Y,[&](auto* E){E->EventReference.SetExternalMember(Name,Type);E->bOverrideFunction=true;});
        N->NodePosX=X; N->NodePosY=Y;
        N->SetEnabledState(ENodeEnabledState::Enabled);
        return Then(N);
    }
    UK2Node_InputKey* Key(FKey KeyName,int X,int Y)
    {
        return Place<UK2Node_InputKey>(X,Y,[&](auto* N){N->InputKey=KeyName; N->bConsumeInput=false;});
    }
    Pin* On(AActor* Owner,FName Property,int X,int Y)
    {
        auto* Field=FindFProperty<FMulticastDelegateProperty>(Owner->GetClass(),Property);
        Require(Field!=nullptr,Property.ToString());
        if (!Field) return nullptr;
        return Then(Place<UK2Node_ActorBoundEvent>(X,Y,[&](auto* N){N->InitializeActorBoundEventParams(Owner,Field);}));
    }
    void DefaultGraph()
    {
        for(auto& N:G->Nodes)
            if (N && N->IsA<UK2Node_Event>()) N->bCommentBubbleVisible=false;
    }
};

static void Vehicle(UBlueprint* BP)
{
    auto* SCS=BP->SimpleConstructionScript.Get();
    auto Add=[&](UClass* Cls,FName Name)
    {
        auto* Part=SCS->CreateNode(Cls,Name);
        Part->SetParent(GetDefault<ACharacter>()->GetCapsuleComponent());
        SCS->AddNode(Part);
        return Part->ComponentTemplate.Get();
    };
    auto* Cam=CastChecked<UCameraComponent>(Add(UCameraComponent::StaticClass(),TEXT("SurveyCamera")));
    Cam->SetRelativeLocationAndRotation(V(255,1530,1350),FRotator(-39.,-90.,0.));
    Cam->FieldOfView=68.f;
    Cam->bConstrainAspectRatio=false;Cam->bUsePawnControlRotation=false;
    Cam->bAutoActivate=true;
    int32 Serial=0;
    auto Shape=[&](const TCHAR* Name,V Centre,V Dimensions,const TCHAR* Colour,const TCHAR* Kind=TEXT("Cube"),double Roll=0.)
    {
        const FName Tag(*FString::Printf(TEXT("%s_%02d"),Name,++Serial));
        auto* M=CastChecked<UStaticMeshComponent>(Add(UStaticMeshComponent::StaticClass(),Tag));
        const FString Path=FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"),Kind,Kind);
        const FString Mat=FString::Printf(TEXT("/Game/SpanStation/Paint/M_%s.M_%s"),Colour,Colour);
        auto* ShapeAsset=LoadObject<UStaticMesh>(nullptr,*Path);
        auto* Shade=LoadObject<UMaterialInterface>(nullptr,*Mat);
        Require(ShapeAsset && Shade,Mat);
        M->SetMobility(EComponentMobility::Movable);
        M->SetStaticMesh(ShapeAsset);M->SetMaterial(0,Shade);
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetGenerateOverlapEvents(false);
        M->SetCanEverAffectNavigation(false);
        M->SetRelativeLocationAndRotation(Centre,FRotator(0,0,Roll));
        M->SetRelativeScale3D(Dimensions*.01);
    };
    // 100 kg parcel cart. All bodywork is cosmetic. CharacterMovement uses its capsule.
    Shape(TEXT("Chassis"),V(0,0,-52),V(112,72,24),TEXT("Ink"));
    Shape(TEXT("Cab"),V(-4,0,-22),V(98,78,51),TEXT("Amber"));
    Shape(TEXT("Shoulder"),V(0,0,5),V(114,82,10),TEXT("Ink"));
    Shape(TEXT("Window"),V(4,0,29),V(86,70,40),TEXT("Glass"));
    Shape(TEXT("Roof"),V(0,0,52),V(110,78,11),TEXT("Cream"));
    Shape(TEXT("Stem"),V(-30,0,68),V(4,4,26),TEXT("Ink"));
    Shape(TEXT("Beacon"),V(-30,0,83),V(19,19,15),TEXT("Red"),TEXT("Sphere"));
    for (double Side : {-1.,1.})
    {
        Shape(TEXT("Plate"),V(-7,Side*39.2,-22),V(40,3,25),TEXT("Cream"));
        Shape(TEXT("Chevron"),V(-7,Side*41,-21),V(26,2,6),TEXT("Teal"));
        Shape(TEXT("FrontLight"),V(47,Side*21,-19),V(7,20,12),TEXT("Glow"));
        Shape(TEXT("TailLight"),V(-54,Side*21,-19),V(6,14,12),TEXT("Red"));
        Shape(TEXT("Pillar"),V(22,Side*35,28),V(4,4,40),TEXT("Cream"));
        for (double End : {-1.,1.})
        {
            Shape(TEXT("Tyre"),V(End*36,Side*38,-64),V(47,47,22),TEXT("Rubber"),TEXT("Cylinder"),90.);
            Shape(TEXT("Rim"),V(End*36,Side*49,-64),V(27,27,4),TEXT("Cream"),TEXT("Cylinder"),90.);
            Shape(TEXT("Hub"),V(End*36,Side*52,-64),V(12,12,3),TEXT("Ink"),TEXT("Cylinder"),90.);
        }
    }
    Board B(BP);
    if (!OK) return;
    B.Label(-85,-90,2450,1580,TEXT("01   驾驶试载车   /   直接读取玩家按键，无需增加项目输入映射"));
    Pin* Step=B.When(AActor::StaticClass(),TEXT("ReceiveTick"),0,40);
    const TCHAR* Keys[]={TEXT("D"),TEXT("A"),TEXT("W"),TEXT("S")};
    const TCHAR* Dirs[]={TEXT("1,0,0"),TEXT("-1,0,0"),TEXT("0,-1,0"),TEXT("0,1,0")};
    for (int I=0;I<4;++I)
    {
        const int X=I*392+660, Y=40+I*338;
        auto* Controller=B.Call<Lib>(TEXT("GetPlayerController"),X-566,Y+148);
        auto* Down=B.Call<APlayerController>(TEXT("IsInputKeyDown"),X-264,Y+148,B.Val(Controller));
        B.Set(Down,TEXT("Key"),Keys[I]);
        auto* Apply=B.Call<APawn>(TEXT("AddMovementInput"),X+282,Y,nullptr,Step);
        B.Set(Apply,TEXT("WorldDirection"),Dirs[I]);
        auto* Axis=B.Call<Math>(TEXT("SelectFloat"),X+12,Y+144);
        B.Set(Axis,TEXT("A"),TEXT("1.0")); B.Set(Axis,TEXT("B"),TEXT("0.0"));
        B.Wire(B.Val(Down),B.Find(Axis,TEXT("bPickA")));
        B.Wire(B.Val(Axis),B.Find(Apply,TEXT("ScaleValue")));
        Step=B.Then(Apply);
    }
    B.Label(-85,1560,1110,420,TEXT("02   跳起卸载   /   落地后重新计入接触载荷"),FLinearColor(.22f,.13f,.045f));
    auto* Space=B.Key(EKeys::SpaceBar,0,1670);
    B.Call<ACharacter>(TEXT("Jump"),350,1640,nullptr,Space->GetPressedPin());
    B.Call<ACharacter>(TEXT("StopJumping"),542,1810,nullptr,Space->GetReleasedPin());
    B.DefaultGraph();
}

static UFont* StationFont(const TCHAR* Name,int32 Size)
{
    const FString Path=FString(TEXT("/Game/SpanStation/"))+Name;
    UPackage* Pkg=CreatePackage(*Path);
    auto* Font=NewObject<UFont>(Pkg,FName(Name),RF_Public|RF_Standalone);
    Font->FontCacheType=EFontCacheType::Runtime;
    Font->LegacyFontSize=Size;
    // Use the same runtime composite and CJK fallback as the default Canvas fonts.
    Font->RuntimeFontSource=ERuntimeFontSource::CoreStyleDefault;
    Font->LegacyFontName=Size>=16?TEXT("Bold"):TEXT("Regular");
    FAssetRegistryModule::AssetCreated(Font);
    Pkg->MarkPackageDirty();
    auto Dest=FPackageName::LongPackageNameToFilename(Path,FPackageName::GetAssetPackageExtension());
    FSavePackageArgs Opts;
    Opts.TopLevelFlags=RF_Public|RF_Standalone;
    Require(UPackage::SavePackage(Pkg,Font,*Dest,Opts),Path);
    return Font;
}

static void StationHUD(UBlueprint* BP)
{
    Board B(BP);
    if (!OK) return;
    B.Label(-80,-104,2410,600,TEXT("操作说明   /   删除本 HUD 或在游戏模式里切换为自己的界面"));
    Pin* Step=B.When(AHUD::StaticClass(),TEXT("ReceiveDrawHUD"),0,0);
    auto Rect=[&](int X,int Y,int Width,int Height,FLinearColor Color,int NodeX)
    {
        auto* N=B.Call<AHUD>(TEXT("DrawRect"),NodeX,0,nullptr,Step);
        B.Set(N,TEXT("RectColor"),Color.ToString());
        B.Set(N,TEXT("ScreenX"),FString::FromInt(X));B.Set(N,TEXT("ScreenY"),FString::FromInt(Y));
        B.Set(N,TEXT("ScreenW"),FString::FromInt(Width));B.Set(N,TEXT("ScreenH"),FString::FromInt(Height));
        Step=B.Then(N);
    };
    UFont* Title=StationFont(TEXT("Font_StationTitle"),17);
    UFont* Detail=StationFont(TEXT("Font_Controls"),12);
    auto Words=[&](const TCHAR* What,int X,int Y,double Scale,FLinearColor Color,int NodeX)
    {
        auto* N=B.Call<AHUD>(TEXT("DrawText"),NodeX,0,nullptr,Step);
        B.Set(N,TEXT("Text"),What);B.Set(N,TEXT("TextColor"),Color.ToString());
        B.Set(N,TEXT("ScreenX"),FString::FromInt(X));B.Set(N,TEXT("ScreenY"),FString::FromInt(Y));
        B.Schema->TrySetDefaultObject(*B.Find(N,TEXT("Font")),Scale>1.5?Title:Detail);
        B.Set(N,TEXT("Scale"),TEXT("1.0"));
        Step=B.Then(N);
    };
    Rect(23,21,650,91,FLinearColor(.007f,.034f,.045f,.94f),300);
    Rect(23,21,6,91,FLinearColor(.97f,.48f,.055f),604);
    Words(TEXT("验桥站   /   100 kg 试载车          A   加固桥      B   危桥"),46,30,1.74,FLinearColor(1.f,.88f,.6f),915);
    Words(TEXT("W A S D  移动     空格  跳跃     T  加 100 kg     Y  卸货     R  复位     按住 C  全景"),46,71,1.26,FLinearColor(.8f,.94f,.93f),1550);
    B.DefaultGraph();
}
}  // namespace Station

bool UStationGraphLibrary::MakeStationClasses()
{
    using namespace Station;
    OK=true;
    UBlueprint* Cart=Blueprint(TEXT("BP_LoadCart"),ACharacter::StaticClass());
    if (!OK) return false;
    Vehicle(Cart);
    if (!Compile(Cart)) return false;
    auto* CartDefault=CastChecked<ACharacter>(Cart->GeneratedClass->GetDefaultObject());
    CartDefault->Modify();
    CartDefault->bUseControllerRotationYaw=false;
    auto* Move=CartDefault->GetCharacterMovement();
    Move->MaxWalkSpeed=455.f;Move->JumpZVelocity=388.f;Move->Mass=100.f;
    Move->MaxAcceleration=3800.f; Move->BrakingDecelerationWalking=3300.f;
    Move->AirControl=.64f;
    if (!Save(Cart)) return false;
    auto* HUD=Blueprint(TEXT("BP_StationHUD"),AHUD::StaticClass());
    if (!OK) return false;
    StationHUD(HUD);
    if (!Compile(HUD) || !Save(HUD)) return false;
    auto* Mode=Blueprint(TEXT("BP_StationMode"),AGameModeBase::StaticClass());
    if (!Compile(Mode)) return false;
    auto* Defaults=CastChecked<AGameModeBase>(Mode->GeneratedClass->GetDefaultObject());
    Defaults->Modify();
    Defaults->DefaultPawnClass=Cart->GeneratedClass;
    Defaults->HUDClass=HUD->GeneratedClass;
    return Save(Mode);
}

bool UStationGraphLibrary::WireStation(AActor* Strong,AActor* Weak,AActor* CrateA,AActor* CrateB,
    AActor* MeterA,AActor* MeterB,AActor* Alarm,AActor* Overview)
{
    using namespace Station;
    OK=true;
    if (!Strong || !Weak || !CrateA || !CrateB || !MeterA || !MeterB || !Alarm || !Overview) return false;
    UWorld* World=Strong->GetWorld();
    ULevel* Level=Strong->GetLevel();
    auto* Mode=LoadClass<AGameModeBase>(nullptr,TEXT("/Game/SpanStation/BP_StationMode.BP_StationMode_C"));
    if (!World || !Level || !Mode) return false;
    World->GetWorldSettings()->Modify();
    World->GetWorldSettings()->DefaultGameMode=Mode;
    ULevelScriptBlueprint* Script=Level->GetLevelScriptBlueprint();
    if (!Script) return false;
    Board B(Script);
    if (!OK) return false;

    auto SetHidden=[&](AActor* Actor,Pin* Step,bool bHide,int X,int Y,Pin* From=nullptr)
    {
        auto* Action=B.Call<AActor>(TEXT("SetActorHiddenInGame"),X,Y,B.Actor(Actor,X-150,Y+200),Step);
        if (From) B.Wire(From,B.Find(Action,TEXT("bNewHidden")));
        else B.Set(Action,TEXT("bNewHidden"),bHide?TEXT("true"):TEXT("false"));
        return B.Then(Action);
    };
    const FLinearColor Rose(.37f,.076f,.039f),Gold(.285f,.17f,.038f),Blue(.032f,.13f,.24f);
    AActor* Bridges[]={Strong,Weak};
    AActor* Crates[]={CrateA,CrateB};
    AActor* Meters[]={MeterA,MeterB};
    // The graph uses ordinary K2 nodes and literal references to the two placed bridge actors.
    B.Label(-64,-96,2720,506,TEXT("01   T 跨中加载   /   两桥各放 100 kg，同名 TestBox 再次设置会覆盖而不会叠加"),Gold);
    Pin* Step=B.Key(EKeys::T,0,20)->GetPressedPin();
    for (int I=0;I<2;++I)
    {
        const int X=270+I*1180;
        auto* Set=B.Call<ASpanWalkway>(TEXT("SetCargo"),X,0,B.Actor(Bridges[I],X-222,220),Step);
        B.Set(Set,TEXT("CargoId"),TEXT("TestBox")); B.Set(Set,TEXT("MassKg"),TEXT("100.0"));
        const V Centre=Bridges[I]->GetActorLocation()+V(800.,0.,0.);
        B.Set(Set,TEXT("WorldPoint"),FString::Printf(TEXT("%.2f,%.2f,%.2f"),Centre.X,Centre.Y,Centre.Z));
        auto* Neg=B.Call<Math>(TEXT("Not_PreBool"),X+410,105);
        B.Wire(B.Val(Set),B.Find(Neg,TEXT("A")));
        Step=SetHidden(Crates[I],B.Then(Set),false,X+746,0,B.Val(Neg));
    }
    B.Label(-64,500,2720,488,TEXT("02   Y 卸载   /   不重建，已损坏的桥保持断裂"),Gold);
    Step=B.Key(EKeys::Y,0,620)->GetPressedPin();
    for (int I=0;I<2;++I)
    {
        const int X=270+I*1180;
        auto* Remove=B.Call<ASpanWalkway>(TEXT("RemoveCargo"),X,610,B.Actor(Bridges[I],X-210,835),Step);
        B.Set(Remove,TEXT("CargoId"),TEXT("TestBox"));
        Step=SetHidden(Crates[I],B.Then(Remove),true,X+746,610);
    }
    B.Label(-64,1076,3450,720,TEXT("03   R 修复并归位   /   重建两桥，清空箱子与灯光，传送试载车，清零速度"));
    Step=B.Key(EKeys::R,0,1210)->GetPressedPin();
    for (int I=0;I<2;++I)
    {
        const int X=260+I*747;
        auto* Repair=B.Call<ASpanWalkway>(TEXT("RebuildWalkway"),X,1210,B.Actor(Bridges[I],X-212,1405),Step);
        Step=SetHidden(Crates[I],B.Then(Repair),true,X+398,1210);
    }
    Step=SetHidden(Alarm,Step,true,1778,1210);
    auto* Hero=B.Call<Lib>(TEXT("GetPlayerCharacter"),1990,1550);
    auto* Warp=B.Call<AActor>(TEXT("K2_SetActorLocation"),2340,1210,B.Val(Hero),Step);
    B.Set(Warp,TEXT("NewLocation"),TEXT("-1240,335,101"));
    B.Set(Warp,TEXT("bTeleport"),TEXT("true"));
    auto* Motion=B.Get(ACharacter::StaticClass(),TEXT("CharacterMovement"),B.Val(Hero),2530,1590);
    B.Call<UMovementComponent>(TEXT("StopMovementImmediately"),2912,1210,Motion,B.Then(Warp));

    B.Label(-64,1900,2720,526,TEXT("04   订阅桥梁事件   /   危桥超载亮灯。发生断裂时隐藏对应的箱子。R 会清除指示灯"),Rose);
    Step=B.On(Weak,TEXT("OnOverload"),0,2020);
    SetHidden(Alarm,Step,false,420,2020);
    for (int I=0;I<2;++I)
    {
        int X=906+I*858;
        Step=B.On(Bridges[I],TEXT("OnBreak"),X,2020);
        SetHidden(Crates[I],Step,true,X+418,2020);
    }

    B.Label(-64,2530,3380,1590,TEXT("05   每 0.1 秒读 Last Report   /   取 Peak Ratio 转为百分数。断桥后保留最后的超载读数"),Blue);
    Step=B.When(AActor::StaticClass(),TEXT("ReceiveBeginPlay"),0,2660);
    auto* Interval=B.Call<AActor>(TEXT("SetActorTickInterval"),335,2660,nullptr,Step);
    B.Set(Interval,TEXT("TickInterval"),TEXT("0.1"));
    Step=B.When(AActor::StaticClass(),TEXT("ReceiveTick"),0,2940);
    for (int I=0;I<2;++I)
    {
        const int Y=3080+I*570;
        auto* Bridge=B.Actor(Bridges[I],0,Y+60);
        Pin* Data=B.Get(ASpanWalkway::StaticClass(),TEXT("LastReport"),Bridge,290,Y+60);
        auto* Break=B.Place<UK2Node_BreakStruct>(597,Y,[](auto* N){N->StructType=FSpanReport::StaticStruct();});
        B.Wire(Data,B.Find(Break,TEXT("SpanReport"),EGPD_Input));
        auto* Times=B.Call<Math>(TEXT("Multiply_DoubleDouble"),1020,Y+130);
        B.Wire(B.Find(Break,TEXT("PeakRatio"),EGPD_Output),B.Find(Times,TEXT("A")));
        B.Set(Times,TEXT("B"),TEXT("100.0"));
        auto* AsText=B.Call<UKismetTextLibrary>(TEXT("Conv_DoubleToText"),1380,Y+130);
        B.Set(AsText,TEXT("MinimumFractionalDigits"),TEXT("1"));
        B.Set(AsText,TEXT("MaximumFractionalDigits"),TEXT("1"));
        B.Set(AsText,TEXT("bUseGrouping"),TEXT("false"));
        B.Wire(B.Val(Times),B.Find(AsText,TEXT("Value")));
        auto* TextComp=B.Get(ATextRenderActor::StaticClass(),TEXT("TextRender"),B.Actor(Meters[I],1228,Y-38),1552,Y-38);
        auto* Display=B.Call<UTextRenderComponent>(TEXT("K2_SetText"),1980+I*605,Y-140,TextComp,Step);
        B.Wire(B.Val(AsText),B.Find(Display,TEXT("Value")));
        Step=B.Then(Display);
    }
    B.Label(-64,4200,2200,802,TEXT("06   按住 C 俯瞰整个试验站，松开后重新跟随试载车"),Blue);
    auto* Key=B.Key(EKeys::C,0,4390);
    for (int I=0;I<2;++I)
    {
        const int Y=I?4680:4300;
        auto* Controller=B.Val(B.Call<Lib>(TEXT("GetPlayerController"),421,Y+86));
        auto* To=I?B.Val(B.Call<Lib>(TEXT("GetPlayerCharacter"),737,Y+170)):B.Actor(Overview,829,Y+176);
        auto* Switch=B.Call<APlayerController>(TEXT("SetViewTargetWithBlend"),1290,Y,Controller,
            I?Key->GetReleasedPin():Key->GetPressedPin());
        B.Wire(To,B.Find(Switch,TEXT("NewViewTarget")));
        B.Set(Switch,TEXT("BlendTime"),TEXT("0.16"));
    }
    B.DefaultGraph();
    if (!Compile(Script)) return false;
    UE_LOG(LogTemp,Display,TEXT("STATION_LEVEL nodes=%d"),B.G->Nodes.Num());
    Level->MarkPackageDirty();
    return true;
}
