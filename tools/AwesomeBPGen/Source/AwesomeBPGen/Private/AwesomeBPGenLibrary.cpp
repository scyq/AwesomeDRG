#include "AwesomeBPGenLibrary.h"

#include "AssetRegistryModule.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/UserDefinedStruct.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "K2Node_AddDelegate.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallArrayFunction.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_GetDataTableRow.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_InputKey.h"
#include "K2Node_MakeArray.h"
#include "K2Node_Self.h"
#include "K2Node_SpawnActorFromClass.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetArrayLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/StructureEditorUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundBase.h"
#include "UObject/SavePackage.h"
#include "UserDefinedStructure/UserDefinedStructEditorData.h"

DEFINE_LOG_CATEGORY_STATIC(LogAwesomeBPGen, Log, All);

namespace
{

FString PackagePathToFilename(const FString& PackagePath)
{
	return FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
}

bool SaveAssetPackage(UObject* Asset)
{
	if (!Asset)
	{
		UE_LOG(LogAwesomeBPGen, Error, TEXT("SaveAssetPackage: Asset is null"));
		return false;
	}
	UPackage* Pkg = Asset->GetOutermost();
	Pkg->MarkPackageDirty();
	const FString Filename = PackagePathToFilename(Pkg->GetName());
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
	FAssetRegistryModule::AssetCreated(Asset);
	const bool bSaved = UPackage::SavePackage(Pkg, Asset, RF_Public | RF_Standalone, *Filename, GError, nullptr, false, true, SAVE_NoError);
	if (!bSaved)
	{
		UE_LOG(LogAwesomeBPGen, Error, TEXT("Failed to save package %s -> %s"), *Pkg->GetName(), *Filename);
	}
	else
	{
		UE_LOG(LogAwesomeBPGen, Log, TEXT("[OK] Saved %s -> %s"), *Pkg->GetName(), *Filename);
	}
	return bSaved;
}

UClass* FindRequiredClass(const TCHAR* ClassName)
{
	UClass* Cls = FindObject<UClass>(ANY_PACKAGE, ClassName);
	if (!Cls)
	{
		UE_LOG(LogAwesomeBPGen, Error, TEXT("Required class not found: %s"), ClassName);
	}
	return Cls;
}

UClass* FindPropOwnerClass(UClass* StartClass, FName PropName)
{
	if (!StartClass)
	{
		return nullptr;
	}
	if (FProperty* Prop = StartClass->FindPropertyByName(PropName))
	{
		return Prop->GetOwnerClass();
	}
	UE_LOG(LogAwesomeBPGen, Error, TEXT("Property '%s' not found on class '%s'"), *PropName.ToString(), *StartClass->GetName());
	return StartClass;
}

UFunction* FindRequiredFunction(UClass* OwnerClass, FName FuncName)
{
	if (!OwnerClass)
	{
		UE_LOG(LogAwesomeBPGen, Error, TEXT("FindRequiredFunction: OwnerClass is null for %s"), *FuncName.ToString());
		return nullptr;
	}
	UFunction* Fn = OwnerClass->FindFunctionByName(FuncName);
	if (!Fn)
	{
		UE_LOG(LogAwesomeBPGen, Error, TEXT("Function '%s' not found on class '%s'"), *FuncName.ToString(), *OwnerClass->GetName());
	}
	return Fn;
}

FEdGraphPinType MakeSimplePinType(FName Category, UObject* SubCatObj = nullptr, EPinContainerType Container = EPinContainerType::None)
{
	FEdGraphPinType T;
	T.PinCategory = Category;
	T.PinSubCategoryObject = SubCatObj;
	T.ContainerType = Container;
	return T;
}

FEdGraphPinType PinFloat() { return MakeSimplePinType(UEdGraphSchema_K2::PC_Float); }
FEdGraphPinType PinInt() { return MakeSimplePinType(UEdGraphSchema_K2::PC_Int); }
FEdGraphPinType PinBool() { return MakeSimplePinType(UEdGraphSchema_K2::PC_Boolean); }
FEdGraphPinType PinVector() { return MakeSimplePinType(UEdGraphSchema_K2::PC_Struct, TBaseStructure<FVector>::Get()); }
FEdGraphPinType PinRotator() { return MakeSimplePinType(UEdGraphSchema_K2::PC_Struct, TBaseStructure<FRotator>::Get()); }
FEdGraphPinType PinObj(UClass* Cls, EPinContainerType Container = EPinContainerType::None)
{
	return MakeSimplePinType(UEdGraphSchema_K2::PC_Object, Cls, Container);
}

/** 创建或彻底重建一个干净的 Blueprint（避免旧节点/旧图残留导致重复编译错误）。 */
UBlueprint* CreateCleanBlueprint(const FString& PackagePath, const FString& AssetName, UClass* ParentClass)
{
	UPackage* Pkg = CreatePackage(*PackagePath);
	Pkg->FullyLoad();

	if (UObject* Existing = StaticFindObjectFast(UObject::StaticClass(), Pkg, FName(*AssetName)))
	{
		Existing->ClearFlags(RF_Public | RF_Standalone);
		Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_ForceNoResetLoaders);
	}

	UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
		ParentClass,
		Pkg,
		FName(*AssetName),
		BPTYPE_Normal,
		UBlueprint::StaticClass(),
		UBlueprintGeneratedClass::StaticClass(),
		FName("AwesomeBPGen"));

	if (BP && BP->UbergraphPages.Num() > 0)
	{
		UEdGraph* EventGraph = BP->UbergraphPages[0];
		TArray<UEdGraphNode*> OldNodes = EventGraph->Nodes;
		for (UEdGraphNode* N : OldNodes)
		{
			EventGraph->RemoveNode(N);
		}
	}
	return BP;
}

/** 创建或就地增量更新 ST_PortalGunConfig 结构体（保留已有字段 GUID，防止引用它的蓝图产生断连警告）。 */
UUserDefinedStruct* BuildPortalGunStruct(const FString& PackagePath, const FString& AssetName)
{
	UPackage* Pkg = CreatePackage(*PackagePath);
	Pkg->FullyLoad();

	UUserDefinedStruct* Struct = Cast<UUserDefinedStruct>(StaticFindObjectFast(UUserDefinedStruct::StaticClass(), Pkg, FName(*AssetName)));
	const bool bIsNewStruct = (Struct == nullptr);
	TArray<FGuid> InitialGuids;

	if (bIsNewStruct)
	{
		Struct = FStructureEditorUtils::CreateUserDefinedStruct(Pkg, FName(*AssetName), RF_Public | RF_Standalone);
		if (!Struct)
		{
			UE_LOG(LogAwesomeBPGen, Error, TEXT("Failed to create UserDefinedStruct %s"), *PackagePath);
			return nullptr;
		}
		TArray<FStructVariableDescription>& Descs = FStructureEditorUtils::GetVarDesc(Struct);
		for (const FStructVariableDescription& D : Descs)
		{
			InitialGuids.Add(D.VarGuid);
		}
	}

	struct FFieldSpec
	{
		const TCHAR* Name;
		FEdGraphPinType Type;
		const TCHAR* DefaultVal;
	};

	const TArray<FFieldSpec> Fields = {
		{TEXT("MaxFireRange"),         PinFloat(),   TEXT("10000.0")},
		{TEXT("FireCooldown"),         PinFloat(),   TEXT("0.25")},
		{TEXT("PortalExitOffset"),     PinFloat(),   TEXT("135.0")},
		{TEXT("MomentumMultiplier"),   PinFloat(),   TEXT("1.15")},
		{TEXT("MinExitSpeed"),         PinFloat(),   TEXT("650.0")},
		{TEXT("MaxExitSpeed"),         PinFloat(),   TEXT("2800.0")},
		{TEXT("TeleportCooldown"),     PinFloat(),   TEXT("0.60")},
		{TEXT("FallImmunityDuration"), PinFloat(),   TEXT("4.0")},
		{TEXT("PortalScale"),          PinFloat(),   TEXT("1.75")},
		{TEXT("EnableSceneCapture"),   PinBool(),    TEXT("true")},
		{TEXT("FP_Offset"),            PinVector(),  TEXT("0.0,-2.0,7.0")},
		{TEXT("FP_Rotation"),          PinRotator(), TEXT("0.0,90.0,0.0")},
		{TEXT("FP_Scale"),             PinFloat(),   TEXT("0.85")},
	};

	for (const FFieldSpec& F : Fields)
	{
		FGuid ExistingGuid;
		{
			const TArray<FStructVariableDescription>& Descs = FStructureEditorUtils::GetVarDesc(Struct);
			for (const FStructVariableDescription& D : Descs)
			{
				if (D.FriendlyName.Equals(F.Name, ESearchCase::IgnoreCase))
				{
					ExistingGuid = D.VarGuid;
					break;
				}
			}
		}

		if (ExistingGuid.IsValid())
		{
			FStructureEditorUtils::ChangeVariableDefaultValue(Struct, ExistingGuid, F.DefaultVal);
		}
		else
		{
			if (!FStructureEditorUtils::AddVariable(Struct, F.Type))
			{
				UE_LOG(LogAwesomeBPGen, Error, TEXT("Failed to add struct field %s"), F.Name);
				return nullptr;
			}
			TArray<FStructVariableDescription>& Descs = FStructureEditorUtils::GetVarDesc(Struct);
			const FGuid NewGuid = Descs.Last().VarGuid;
			FStructureEditorUtils::RenameVariable(Struct, NewGuid, F.Name);
			FStructureEditorUtils::ChangeVariableDefaultValue(Struct, NewGuid, F.DefaultVal);
		}
	}

	for (const FGuid& G : InitialGuids)
	{
		FStructureEditorUtils::RemoveVariable(Struct, G);
	}

	FStructureEditorUtils::CompileStructure(Struct);
	SaveAssetPackage(Struct);
	return Struct;
}

/** 创建并从 CSV 导入 DT_PortalGunConfig。 */
UDataTable* BuildPortalGunDataTable(const FString& PackagePath, const FString& AssetName, const FString& CsvFilePath, UScriptStruct* RowStruct)
{
	FString CsvText;
	if (!FFileHelper::LoadFileToString(CsvText, *CsvFilePath))
	{
		UE_LOG(LogAwesomeBPGen, Error, TEXT("Failed to read CSV file: %s"), *CsvFilePath);
		return nullptr;
	}

	UPackage* Pkg = CreatePackage(*PackagePath);
	Pkg->FullyLoad();

	if (UObject* Existing = StaticFindObjectFast(UObject::StaticClass(), Pkg, FName(*AssetName)))
	{
		Existing->ClearFlags(RF_Public | RF_Standalone);
		Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_ForceNoResetLoaders);
	}

	UDataTable* DT = NewObject<UDataTable>(Pkg, FName(*AssetName), RF_Public | RF_Standalone);
	DT->RowStruct = RowStruct;
	TArray<FString> Problems = DT->CreateTableFromCSVString(CsvText);
	for (const FString& P : Problems)
	{
		UE_LOG(LogAwesomeBPGen, Warning, TEXT("DataTable CSV import note: %s"), *P);
	}

	UE_LOG(LogAwesomeBPGen, Log, TEXT("[OK] DataTable %s loaded %d row(s)"), *AssetName, DT->GetRowMap().Num());
	SaveAssetPackage(DT);
	return DT;
}

struct FEventParam
{
	FName Name;
	FEdGraphPinType Type;
};

/** 轻量 Blueprint Graph 构建工具类：提供强校验的节点生成与连线接口。 */
struct FBPBuilder
{
	UBlueprint* BP = nullptr;
	UEdGraph* Graph = nullptr;
	const UEdGraphSchema_K2* Schema = nullptr;
	int32 X = 0;
	int32 Y = 0;
	int32 ErrorCount = 0;

	FBPBuilder(UBlueprint* InBP, UEdGraph* InGraph)
		: BP(InBP)
		, Graph(InGraph)
		, Schema(GetDefault<UEdGraphSchema_K2>())
	{
	}

	void SetPos(int32 InX, int32 InY) { X = InX; Y = InY; }
	void StepX(int32 Dx = 320) { X += Dx; }

	void AddMemberVar(FName Name, const FEdGraphPinType& Type, const FString& DefaultVal = FString(), uint64 ExtraFlags = 0, FName RepNotifyFunc = NAME_None)
	{
		FBlueprintEditorUtils::AddMemberVariable(BP, Name, Type, DefaultVal);
		for (FBPVariableDescription& V : BP->NewVariables)
		{
			if (V.VarName == Name)
			{
				V.PropertyFlags |= ExtraFlags;
				if (!RepNotifyFunc.IsNone())
				{
					V.RepNotifyFunc = RepNotifyFunc;
				}
				break;
			}
		}
	}

	template <typename TNode>
	TNode* SpawnNode()
	{
		TNode* Node = NewObject<TNode>(Graph);
		Node->CreateNewGuid();
		Node->NodePosX = X;
		Node->NodePosY = Y;
		Graph->AddNode(Node, false, false);
		return Node;
	}

	UEdGraphPin* Pin(UEdGraphNode* Node, const TCHAR* Name, EEdGraphPinDirection Dir = EGPD_MAX)
	{
		if (!Node)
		{
			UE_LOG(LogAwesomeBPGen, Error, TEXT("Pin('%s'): Node is null"), Name);
			++ErrorCount;
			return nullptr;
		}
		for (UEdGraphPin* P : Node->Pins)
		{
			if (Dir != EGPD_MAX && P->Direction != Dir)
			{
				continue;
			}
			if (P->PinName.ToString().Equals(Name, ESearchCase::IgnoreCase) ||
				P->PinFriendlyName.ToString().Equals(Name, ESearchCase::IgnoreCase))
			{
				return P;
			}
		}
		// 兼容 UserDefinedStruct 带 GUID 后缀的引脚名（如 MaxFireRange_2_XXXX）
		const FString Prefix = FString(Name) + TEXT("_");
		for (UEdGraphPin* P : Node->Pins)
		{
			if (Dir != EGPD_MAX && P->Direction != Dir)
			{
				continue;
			}
			if (P->PinName.ToString().StartsWith(Prefix, ESearchCase::IgnoreCase))
			{
				return P;
			}
		}

		FString Available;
		for (UEdGraphPin* P : Node->Pins)
		{
			Available += FString::Printf(TEXT("[%s/%s dir=%d] "), *P->PinName.ToString(), *P->PinFriendlyName.ToString(), (int32)P->Direction);
		}
		UE_LOG(LogAwesomeBPGen, Error, TEXT("Pin '%s' not found on %s. Available: %s"), Name, *Node->GetName(), *Available);
		++ErrorCount;
		return nullptr;
	}

	UEdGraphPin* ExecIn(UEdGraphNode* Node) { return Pin(Node, *UEdGraphSchema_K2::PN_Execute.ToString(), EGPD_Input); }
	UEdGraphPin* ExecOut(UEdGraphNode* Node) { return Pin(Node, *UEdGraphSchema_K2::PN_Then.ToString(), EGPD_Output); }

	bool Connect(UEdGraphPin* A, UEdGraphPin* B)
	{
		if (!A || !B)
		{
			UE_LOG(LogAwesomeBPGen, Error, TEXT("Connect failed: null pin"));
			++ErrorCount;
			return false;
		}
		const bool bOk = Schema->TryCreateConnection(A, B);
		if (!bOk)
		{
			UE_LOG(LogAwesomeBPGen, Error, TEXT("TryCreateConnection FAILED: %s.%s -> %s.%s"),
				*A->GetOwningNode()->GetName(), *A->PinName.ToString(),
				*B->GetOwningNode()->GetName(), *B->PinName.ToString());
			++ErrorCount;
		}
		return bOk;
	}

	void LinkExec(UEdGraphNode* From, UEdGraphNode* To) { Connect(ExecOut(From), ExecIn(To)); }

	UK2Node_Event* AddEvent(UClass* OwnerClass, FName FuncName)
	{
		UK2Node_Event* Node = SpawnNode<UK2Node_Event>();
		Node->EventReference.SetExternalMember(FuncName, OwnerClass);
		Node->bOverrideFunction = true;
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_CustomEvent* AddCustomEvent(FName EventName, uint32 NetFlags = 0, const TArray<FEventParam>& Params = {})
	{
		UK2Node_CustomEvent* Node = SpawnNode<UK2Node_CustomEvent>();
		Node->CustomFunctionName = EventName;
		Node->FunctionFlags |= NetFlags;
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		for (const FEventParam& P : Params)
		{
			Node->CreateUserDefinedPin(P.Name, P.Type, EGPD_Output);
		}
		return Node;
	}

	UK2Node_CustomEvent* AddCustomEventFromDelegate(FName EventName, FMulticastDelegateProperty* DelProp)
	{
		if (!DelProp || !DelProp->SignatureFunction)
		{
			UE_LOG(LogAwesomeBPGen, Error, TEXT("AddCustomEventFromDelegate: invalid delegate for %s"), *EventName.ToString());
			++ErrorCount;
			return nullptr;
		}
		UK2Node_CustomEvent* Node = UK2Node_CustomEvent::CreateFromFunction(FVector2D(X, Y), Graph, EventName.ToString(), DelProp->SignatureFunction, false);
		return Node;
	}

	UK2Node_CallFunction* AddCall(UClass* OwnerClass, FName FuncName)
	{
		UFunction* Fn = FindRequiredFunction(OwnerClass, FuncName);
		UK2Node_CallFunction* Node = SpawnNode<UK2Node_CallFunction>();
		if (Fn)
		{
			Node->SetFromFunction(Fn);
		}
		else
		{
			++ErrorCount;
		}
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_CallFunction* AddSelfCall(FName FuncName)
	{
		UK2Node_CallFunction* Node = SpawnNode<UK2Node_CallFunction>();
		Node->FunctionReference.SetSelfMember(FuncName);
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_CallArrayFunction* AddArrayCall(FName FuncName)
	{
		UFunction* Fn = FindRequiredFunction(UKismetArrayLibrary::StaticClass(), FuncName);
		UK2Node_CallArrayFunction* Node = SpawnNode<UK2Node_CallArrayFunction>();
		if (Fn)
		{
			Node->SetFromFunction(Fn);
		}
		else
		{
			++ErrorCount;
		}
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_Self* AddSelf()
	{
		UK2Node_Self* Node = SpawnNode<UK2Node_Self>();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_VariableGet* AddGetSelfVar(FName VarName)
	{
		UK2Node_VariableGet* Node = SpawnNode<UK2Node_VariableGet>();
		Node->VariableReference.SetSelfMember(VarName);
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_VariableSet* AddSetSelfVar(FName VarName)
	{
		UK2Node_VariableSet* Node = SpawnNode<UK2Node_VariableSet>();
		Node->VariableReference.SetSelfMember(VarName);
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_VariableGet* AddGetExtVar(UClass* StartClass, FName VarName)
	{
		UClass* Owner = FindPropOwnerClass(StartClass, VarName);
		UK2Node_VariableGet* Node = SpawnNode<UK2Node_VariableGet>();
		Node->VariableReference.SetExternalMember(VarName, Owner);
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_VariableSet* AddSetExtVar(UClass* StartClass, FName VarName)
	{
		UClass* Owner = FindPropOwnerClass(StartClass, VarName);
		UK2Node_VariableSet* Node = SpawnNode<UK2Node_VariableSet>();
		Node->VariableReference.SetExternalMember(VarName, Owner);
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_IfThenElse* AddBranch()
	{
		UK2Node_IfThenElse* Node = SpawnNode<UK2Node_IfThenElse>();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_DynamicCast* AddCast(UClass* TargetClass)
	{
		UK2Node_DynamicCast* Node = SpawnNode<UK2Node_DynamicCast>();
		Node->TargetType = TargetClass;
		Node->SetPurity(false);
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_SpawnActorFromClass* AddSpawnActor(UClass* ActorClass)
	{
		UK2Node_SpawnActorFromClass* Node = SpawnNode<UK2Node_SpawnActorFromClass>();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		if (UEdGraphPin* ClsPin = Node->GetClassPin())
		{
			ClsPin->DefaultObject = ActorClass;
			Node->PinDefaultValueChanged(ClsPin);
			Node->NotifyPinConnectionListChanged(ClsPin);
		}
		if (UEdGraphPin* ResPin = Node->GetResultPin())
		{
			ResPin->PinType = PinObj(ActorClass);
		}
		return Node;
	}

	UK2Node_InputKey* AddInputKey(FKey Key, bool bConsumeInput)
	{
		UK2Node_InputKey* Node = SpawnNode<UK2Node_InputKey>();
		Node->InputKey = Key;
		Node->bConsumeInput = bConsumeInput;
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_AddDelegate* AddDelegateBind(UClass* StartClass, FName DelegatePropName, FMulticastDelegateProperty*& OutDelProp)
	{
		OutDelProp = nullptr;
		UClass* Owner = FindPropOwnerClass(StartClass, DelegatePropName);
		if (Owner)
		{
			OutDelProp = CastField<FMulticastDelegateProperty>(Owner->FindPropertyByName(DelegatePropName));
		}
		UK2Node_AddDelegate* Node = SpawnNode<UK2Node_AddDelegate>();
		if (OutDelProp)
		{
			Node->SetFromProperty(OutDelProp, false, Owner);
		}
		else
		{
			UE_LOG(LogAwesomeBPGen, Error, TEXT("Multicast delegate '%s' not found on '%s'"), *DelegatePropName.ToString(), StartClass ? *StartClass->GetName() : TEXT("null"));
			++ErrorCount;
		}
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_GetDataTableRow* AddGetDataTableRow(UDataTable* DT, FName RowName)
	{
		UK2Node_GetDataTableRow* Node = SpawnNode<UK2Node_GetDataTableRow>();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		if (UEdGraphPin* DTPin = Node->GetDataTablePin())
		{
			DTPin->DefaultObject = DT;
			Node->PinDefaultValueChanged(DTPin);
			Node->NotifyPinConnectionListChanged(DTPin);
			Node->OnDataTableRowListChanged(DT);
		}
		if (UEdGraphPin* RowPin = Node->GetRowNamePin())
		{
			RowPin->DefaultValue = RowName.ToString();
		}
		if (UEdGraphPin* ResPin = Node->GetResultPin())
		{
			ResPin->PinType = MakeSimplePinType(UEdGraphSchema_K2::PC_Struct, DT->RowStruct);
		}
		return Node;
	}

	UK2Node_BreakStruct* AddBreakStruct(UScriptStruct* Struct)
	{
		UK2Node_BreakStruct* Node = SpawnNode<UK2Node_BreakStruct>();
		Node->StructType = Struct;
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	UK2Node_MakeArray* AddMakeArray(int32 NumInputs)
	{
		UK2Node_MakeArray* Node = SpawnNode<UK2Node_MakeArray>();
		Node->NumInputs = NumInputs;
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}
};

bool CompileAndVerifyBlueprint(UBlueprint* BP, int32 BuilderErrors)
{
	if (!BP)
	{
		return false;
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
	FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);

	if (BuilderErrors > 0)
	{
		UE_LOG(LogAwesomeBPGen, Error, TEXT("Blueprint '%s' had %d graph construction error(s)"), *BP->GetName(), BuilderErrors);
		return false;
	}

	if (BP->Status == BS_Error)
	{
		UE_LOG(LogAwesomeBPGen, Error, TEXT("Blueprint '%s' COMPILE FAILED! Dumping node error messages:"), *BP->GetName());
		TArray<UEdGraph*> AllGraphs;
		BP->GetAllGraphs(AllGraphs);
		for (UEdGraph* G : AllGraphs)
		{
			for (UEdGraphNode* N : G->Nodes)
			{
				if (N->bHasCompilerMessage)
				{
					UE_LOG(LogAwesomeBPGen, Error, TEXT("  [%s] %s: %s"), *G->GetName(), *N->GetNodeTitle(ENodeTitleType::ListView).ToString(), *N->ErrorMsg);
				}
			}
		}
		return false;
	}

	UE_LOG(LogAwesomeBPGen, Log, TEXT("[OK] Blueprint '%s' compiled cleanly (Status=%d)"), *BP->GetName(), (int32)BP->Status);
	return SaveAssetPackage(BP);
}

/** 创建空函数图（如 OnRep_* 或辅助函数），返回其 FunctionEntry 节点与图表。 */
UEdGraph* AddFunctionGraphWithEntry(UBlueprint* BP, FName FuncName, UK2Node_FunctionEntry*& OutEntry)
{
	UEdGraph* FuncGraph = FBlueprintEditorUtils::CreateNewGraph(BP, FuncName, UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
	FBlueprintEditorUtils::AddFunctionGraph<UClass>(BP, FuncGraph, true, nullptr);
	OutEntry = nullptr;
	for (UEdGraphNode* N : FuncGraph->Nodes)
	{
		if (UK2Node_FunctionEntry* Entry = Cast<UK2Node_FunctionEntry>(N))
		{
			OutEntry = Entry;
			break;
		}
	}
	return FuncGraph;
}

/** 查找 StaticMesh 中指定名称的材质槽索引。 */
int32 FindMaterialSlotIndex(UStaticMesh* Mesh, const TCHAR* Substring, int32 FallbackIdx)
{
	if (!Mesh)
	{
		return FallbackIdx;
	}
	const TArray<FStaticMaterial>& Mats = Mesh->GetStaticMaterials();
	for (int32 i = 0; i < Mats.Num(); ++i)
	{
		if (Mats[i].MaterialSlotName.ToString().Contains(Substring))
		{
			return i;
		}
	}
	return FallbackIdx;
}

} // namespace

FString UAwesomeBPGenLibrary::Ping()
{
	return TEXT("AwesomeBPGen Ready! (v0.2)");
}

bool UAwesomeBPGenLibrary::BuildScoutPortalGunMod(const FString& CsvFilePath)
{
	UE_LOG(LogAwesomeBPGen, Log, TEXT("============================================================"));
	UE_LOG(LogAwesomeBPGen, Log, TEXT("AwesomeBPGen v0.2: Building CrossGameArsenal Scout Portal Gun"));
	UE_LOG(LogAwesomeBPGen, Log, TEXT("============================================================"));

	// 1. 解析 DRG 原生 Suzie 动态类
	UClass* ClsPlayerChar = FindRequiredClass(TEXT("PlayerCharacter"));
	UClass* ClsGrappleGun = FindRequiredClass(TEXT("GrapplingHookGun"));
	UClass* ClsInventory = FindRequiredClass(TEXT("InventoryComponent"));
	UClass* ClsHealthBase = FindRequiredClass(TEXT("HealthComponentBase"));
	UClass* ClsFSDGameState = FindRequiredClass(TEXT("FSDGameState"));
	if (!ClsPlayerChar || !ClsGrappleGun || !ClsInventory || !ClsHealthBase || !ClsFSDGameState)
	{
		return false;
	}

	// 2. 加载 Mod 自有网格、材质与 16:9 RenderTarget
	UStaticMesh* MeshGun = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/CrossGameArsenal/Meshes/SM_PortalGun_LowPoly.SM_PortalGun_LowPoly"));
	UStaticMesh* MeshRing = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/CrossGameArsenal/Meshes/SM_PortalRing_LowPoly.SM_PortalRing_LowPoly"));
	UStaticMesh* MeshDisc = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/CrossGameArsenal/Meshes/SM_PortalSurface_Disc.SM_PortalSurface_Disc"));
	UMaterialInterface* MatBlue = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CrossGameArsenal/Materials/M_Portal_Blue.M_Portal_Blue"));
	UMaterialInterface* MatOrange = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CrossGameArsenal/Materials/M_Portal_Orange.M_Portal_Orange"));
	UMaterialInterface* MatSurface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CrossGameArsenal/Materials/M_Portal_Surface.M_Portal_Surface"));
	UMaterialInterface* MatCore = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CrossGameArsenal/Materials/M_PortalGun_Core.M_PortalGun_Core"));
	UTextureRenderTarget2D* RTBlue = LoadObject<UTextureRenderTarget2D>(nullptr, TEXT("/Game/CrossGameArsenal/Materials/RT_PortalBlue.RT_PortalBlue"));
	UTextureRenderTarget2D* RTOrange = LoadObject<UTextureRenderTarget2D>(nullptr, TEXT("/Game/CrossGameArsenal/Materials/RT_PortalOrange.RT_PortalOrange"));
	if (!MeshGun || !MeshRing || !MeshDisc || !MatBlue || !MatOrange || !MatSurface || !MatCore || !RTBlue || !RTOrange)
	{
		UE_LOG(LogAwesomeBPGen, Error, TEXT("Missing mesh/material/RT assets! Run sync_ue_assets.py first."));
		return false;
	}

	// 3. 加载 DRG 原版 SFX & VFX 资产（属于 DirectoriesToNeverCook，打包体积增加 0 KB！）
	USoundBase* SfxFire = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SFX/Enemies/Facility/FacilityRollerDrone/FacilityDroneLaserFire_Power_Cue.FacilityDroneLaserFire_Power_Cue"));
	USoundBase* SfxPortalOpen = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SFX/Enemies/Facility/FacilitySwarmer/FacilityRobotsSpawnInZap_Cue.FacilityRobotsSpawnInZap_Cue"));
	USoundBase* SfxTeleport = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SFX/Enemies/Facility/FacilityBoss/Caretaker_Phasebomb_TeleportStart_Cue.Caretaker_Phasebomb_TeleportStart_Cue"));
	UParticleSystem* VfxPortalOpen = LoadObject<UParticleSystem>(nullptr, TEXT("/Game/Art/Particles/P_ShieldDisruption.P_ShieldDisruption"));
	UParticleSystem* VfxTeleport = LoadObject<UParticleSystem>(nullptr, TEXT("/Game/GameElements/Bar/DrinkEffects/P_BeerEffect_WormHoleTeleport.P_BeerEffect_WormHoleTeleport"));
	if (!SfxFire || !SfxPortalOpen || !SfxTeleport || !VfxPortalOpen || !VfxTeleport)
	{
		UE_LOG(LogAwesomeBPGen, Error, TEXT("Failed to load one or more native DRG SFX/VFX assets from mounted pak!"));
		return false;
	}

	const int32 CoreSlotIdx = FindMaterialSlotIndex(MeshGun, TEXT("Core"), 2);
	UE_LOG(LogAwesomeBPGen, Log, TEXT("Detected M_PortalGun_Core material slot index = %d"), CoreSlotIdx);

	// 4. 生成/增量更新 ST_PortalGunConfig 与 DT_PortalGunConfig
	UUserDefinedStruct* PortalStruct = BuildPortalGunStruct(TEXT("/Game/CrossGameArsenal/Data/ST_PortalGunConfig"), TEXT("ST_PortalGunConfig"));
	if (!PortalStruct)
	{
		return false;
	}
	UDataTable* PortalDT = BuildPortalGunDataTable(TEXT("/Game/CrossGameArsenal/Data/DT_PortalGunConfig"), TEXT("DT_PortalGunConfig"), CsvFilePath, PortalStruct);
	if (!PortalDT)
	{
		return false;
	}

	// =========================================================================
	// 5. 构建 BP_PortalActor (含放大尺寸、实时门内透视、传送音效/特效、摔落缓冲保护)
	// =========================================================================
	UBlueprint* BP_Portal = CreateCleanBlueprint(TEXT("/Game/CrossGameArsenal/Blueprints/BP_PortalActor"), TEXT("BP_PortalActor"), AActor::StaticClass());
	if (!BP_Portal)
	{
		return false;
	}
	if (AActor* CDO = Cast<AActor>(BP_Portal->GeneratedClass->GetDefaultObject()))
	{
		CDO->SetReplicates(true);
		CDO->SetReplicatingMovement(true);
		CDO->bAlwaysRelevant = true;
		CDO->PrimaryActorTick.bCanEverTick = true;
		CDO->PrimaryActorTick.bStartWithTickEnabled = true;
	}

	// SCS 组件：Root -> PortalRing, PortalSurface, TriggerBox, PortalCamera (SceneCapture2D)
	{
		USimpleConstructionScript* SCS = BP_Portal->SimpleConstructionScript;
		USCS_Node* RootNode = SCS->CreateNode(USceneComponent::StaticClass(), TEXT("PortalRoot"));
		SCS->AddNode(RootNode);

		USCS_Node* RingNode = SCS->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("PortalRing"));
		if (UStaticMeshComponent* RingComp = Cast<UStaticMeshComponent>(RingNode->ComponentTemplate))
		{
			RingComp->SetStaticMesh(MeshRing);
			RingComp->SetMaterial(0, MatBlue);
			RingComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			RingComp->SetCastShadow(false);
		}
		RootNode->AddChildNode(RingNode);

		USCS_Node* SurfNode = SCS->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("PortalSurface"));
		if (UStaticMeshComponent* SurfComp = Cast<UStaticMeshComponent>(SurfNode->ComponentTemplate))
		{
			SurfComp->SetStaticMesh(MeshDisc);
			SurfComp->SetMaterial(0, MatSurface);
			SurfComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			SurfComp->SetCastShadow(false);
		}
		RootNode->AddChildNode(SurfNode);

		USCS_Node* BoxNode = SCS->CreateNode(UBoxComponent::StaticClass(), TEXT("TriggerBox"));
		if (UBoxComponent* BoxComp = Cast<UBoxComponent>(BoxNode->ComponentTemplate))
		{
			// 放大触发厚度与范围（再乘 PortalScale），高速飞跃时绝不漏触发
			BoxComp->InitBoxExtent(FVector(75.0f, 92.0f, 132.0f));
			BoxComp->SetRelativeLocation(FVector(30.0f, 0.0f, 0.0f));
			BoxComp->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
			BoxComp->SetGenerateOverlapEvents(true);
		}
		RootNode->AddChildNode(BoxNode);

		USCS_Node* CamNode = SCS->CreateNode(USceneCaptureComponent2D::StaticClass(), TEXT("PortalCamera"));
		if (USceneCaptureComponent2D* CamComp = Cast<USceneCaptureComponent2D>(CamNode->ComponentTemplate))
		{
			CamComp->bCaptureEveryFrame = false;
			CamComp->bCaptureOnMovement = false;
			CamComp->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
			CamComp->FOVAngle = 90.0f;
			CamComp->MaxViewDistanceOverride = 6000.0f;
			CamComp->LODDistanceFactor = 1.5f;
			CamComp->TextureTarget = RTBlue;
			CamComp->SetRelativeLocation(FVector(18.0f, 0.0f, 0.0f));
		}
		RootNode->AddChildNode(CamNode);
	}

	// 变量
	FBPBuilder PBuilder(BP_Portal, BP_Portal->UbergraphPages[0]);
	PBuilder.AddMemberVar(TEXT("bIsOrange"), PinBool(), TEXT("false"), CPF_Net | CPF_RepNotify, TEXT("OnRep_bIsOrange"));
	PBuilder.AddMemberVar(TEXT("LinkedPortal"), PinObj(BP_Portal->GeneratedClass), TEXT(""), CPF_Net | CPF_RepNotify, TEXT("OnRep_LinkedPortal"));
	PBuilder.AddMemberVar(TEXT("PortalScale"), PinFloat(), TEXT("1.75"), CPF_Net | CPF_RepNotify, TEXT("OnRep_PortalScale"));
	PBuilder.AddMemberVar(TEXT("EnableSceneCapture"), PinBool(), TEXT("true"), CPF_Net);
	PBuilder.AddMemberVar(TEXT("PortalExitOffset"), PinFloat(), TEXT("135.0"), CPF_Net);
	PBuilder.AddMemberVar(TEXT("MomentumMultiplier"), PinFloat(), TEXT("1.15"), CPF_Net);
	PBuilder.AddMemberVar(TEXT("MinExitSpeed"), PinFloat(), TEXT("650.0"), CPF_Net);
	PBuilder.AddMemberVar(TEXT("MaxExitSpeed"), PinFloat(), TEXT("2800.0"), CPF_Net);
	PBuilder.AddMemberVar(TEXT("TeleportCooldown"), PinFloat(), TEXT("0.60"), CPF_Net);
	PBuilder.AddMemberVar(TEXT("FallImmunityDuration"), PinFloat(), TEXT("4.0"), CPF_Net);
	PBuilder.AddMemberVar(TEXT("SurfaceMID"), PinObj(UMaterialInstanceDynamic::StaticClass()));
	PBuilder.AddMemberVar(TEXT("LastTeleportedActor"), PinObj(AActor::StaticClass()));
	PBuilder.AddMemberVar(TEXT("LastTeleportTime"), PinFloat(), TEXT("-10.0"));
	PBuilder.AddMemberVar(TEXT("ProtectedPlayers"), PinObj(ClsPlayerChar, EPinContainerType::Array));
	PBuilder.AddMemberVar(TEXT("RestoreIdx"), PinInt(), TEXT("0"));

	// 先在 EventGraph 声明供内部/网络调用的 CustomEvents，再预编译一次骨架
	PBuilder.SetPos(0, 720);
	auto* EvTeleportFX = PBuilder.AddCustomEvent(
		TEXT("Multicast_OnTeleportFX"),
		FUNC_Net | FUNC_NetMulticast,
		{
			{TEXT("EnterLoc"), PinVector()},
			{TEXT("ExitLoc"), PinVector()},
		});
	PBuilder.SetPos(0, 1120);
	auto* EvEndFallProt = PBuilder.AddCustomEvent(TEXT("EndFallProtection"));
	PBuilder.SetPos(0, 1380);
	auto* EvRestoreStep = PBuilder.AddCustomEvent(TEXT("Internal_RestoreFallStep"));
	PBuilder.SetPos(0, 1720);
	auto* EvGrantFallProt = PBuilder.AddCustomEvent(
		TEXT("GrantFallProtection"),
		0,
		{{TEXT("TargetPlayer"), PinObj(ClsPlayerChar)}});

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP_Portal);
	FKismetEditorUtilities::CompileBlueprint(BP_Portal, EBlueprintCompileOptions::SkipGarbageCollection);

	// 函数 ApplyPortalVisuals()：同步尺寸缩放、隐藏自身组件、绑定 RT、切换实时透视开关
	{
		UK2Node_FunctionEntry* Entry = nullptr;
		UEdGraph* G = AddFunctionGraphWithEntry(BP_Portal, TEXT("ApplyPortalVisuals"), Entry);
		FBPBuilder FB(BP_Portal, G);

		// 1. 缩放传送门（X 厚度维持 1.0，Y/Z 宽高按 PortalScale 放大）
		FB.SetPos(240, 0);
		auto* GetScale = FB.AddGetSelfVar(TEXT("PortalScale"));
		auto* ClampScale = FB.AddCall(UKismetMathLibrary::StaticClass(), TEXT("FClamp"));
		FB.Connect(FB.Pin(GetScale, TEXT("PortalScale")), FB.Pin(ClampScale, TEXT("Value")));
		FB.Pin(ClampScale, TEXT("Min"))->DefaultValue = TEXT("0.5");
		FB.Pin(ClampScale, TEXT("Max"))->DefaultValue = TEXT("5.0");

		auto* MakeScaleVec = FB.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeVector"));
		FB.Pin(MakeScaleVec, TEXT("X"))->DefaultValue = TEXT("1.0");
		FB.Connect(FB.Pin(ClampScale, TEXT("ReturnValue")), FB.Pin(MakeScaleVec, TEXT("Y")));
		FB.Connect(FB.Pin(ClampScale, TEXT("ReturnValue")), FB.Pin(MakeScaleVec, TEXT("Z")));

		auto* SetActorScale = FB.AddCall(AActor::StaticClass(), TEXT("SetActorScale3D"));
		FB.LinkExec(Entry, SetActorScale);
		FB.Connect(FB.Pin(MakeScaleVec, TEXT("ReturnValue")), FB.Pin(SetActorScale, TEXT("NewScale3D")));

		// 2. 让 PortalCamera 隐藏自身 Actor（避免门自己的面片挡住出口镜头）
		FB.StepX();
		auto* HideSelf = FB.AddCall(USceneCaptureComponent::StaticClass(), TEXT("HideActorComponents"));
		FB.LinkExec(SetActorScale, HideSelf);
		FB.Connect(FB.Pin(FB.AddGetSelfVar(TEXT("PortalCamera")), TEXT("PortalCamera")), FB.Pin(HideSelf, TEXT("self")));
		FB.Connect(FB.Pin(FB.AddSelf(), TEXT("self")), FB.Pin(HideSelf, TEXT("InActor")));

		// 3. 计算 UseRenderTarget = (IsValid(LinkedPortal) && EnableSceneCapture) ? 1.0 : 0.0
		auto* ValidLink = FB.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		FB.Connect(FB.Pin(FB.AddGetSelfVar(TEXT("LinkedPortal")), TEXT("LinkedPortal")), FB.Pin(ValidLink, TEXT("Object")));
		auto* AndLive = FB.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
		FB.Connect(FB.Pin(ValidLink, TEXT("ReturnValue")), FB.Pin(AndLive, TEXT("A")));
		FB.Connect(FB.Pin(FB.AddGetSelfVar(TEXT("EnableSceneCapture")), TEXT("EnableSceneCapture")), FB.Pin(AndLive, TEXT("B")));
		auto* UseRTFloat = FB.AddCall(UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
		FB.Pin(UseRTFloat, TEXT("A"))->DefaultValue = TEXT("1.0");
		FB.Pin(UseRTFloat, TEXT("B"))->DefaultValue = TEXT("0.0");
		FB.Connect(FB.Pin(AndLive, TEXT("ReturnValue")), FB.Pin(UseRTFloat, TEXT("bPickA")));

		// 4. 分支配置蓝门 / 橙门材质与 RenderTarget
		FB.StepX();
		auto* Br = FB.AddBranch();
		FB.LinkExec(HideSelf, Br);
		FB.Connect(FB.Pin(FB.AddGetSelfVar(TEXT("bIsOrange")), TEXT("bIsOrange")), FB.Pin(Br, TEXT("Condition")));

		auto WireColorBranch = [&](UEdGraphPin* ExecPin, UMaterialInterface* RingMat, const TCHAR* ColorStr, UTextureRenderTarget2D* CaptureRT, UTextureRenderTarget2D* DisplayRT, int32 BranchY)
		{
			FB.SetPos(1180, BranchY);
			// 设置 PortalCamera->TextureTarget = CaptureRT
			auto* SetCamRT = FB.AddSetExtVar(USceneCaptureComponent2D::StaticClass(), TEXT("TextureTarget"));
			FB.Connect(ExecPin, FB.ExecIn(SetCamRT));
			FB.Connect(FB.Pin(FB.AddGetSelfVar(TEXT("PortalCamera")), TEXT("PortalCamera")), FB.Pin(SetCamRT, TEXT("self")));
			FB.Pin(SetCamRT, TEXT("TextureTarget"))->DefaultObject = CaptureRT;

			FB.StepX();
			auto* SetMat = FB.AddCall(UPrimitiveComponent::StaticClass(), TEXT("SetMaterial"));
			FB.LinkExec(SetCamRT, SetMat);
			FB.Connect(FB.Pin(FB.AddGetSelfVar(TEXT("PortalRing")), TEXT("PortalRing")), FB.Pin(SetMat, TEXT("self")));
			FB.Pin(SetMat, TEXT("ElementIndex"))->DefaultValue = TEXT("0");
			FB.Pin(SetMat, TEXT("Material"))->DefaultObject = RingMat;

			FB.StepX();
			auto* MakeMID = FB.AddCall(UPrimitiveComponent::StaticClass(), TEXT("CreateDynamicMaterialInstance"));
			FB.LinkExec(SetMat, MakeMID);
			FB.Connect(FB.Pin(FB.AddGetSelfVar(TEXT("PortalSurface")), TEXT("PortalSurface")), FB.Pin(MakeMID, TEXT("self")));
			FB.Pin(MakeMID, TEXT("ElementIndex"))->DefaultValue = TEXT("0");
			FB.Pin(MakeMID, TEXT("SourceMaterial"))->DefaultObject = MatSurface;

			FB.StepX();
			auto* SaveMID = FB.AddSetSelfVar(TEXT("SurfaceMID"));
			FB.LinkExec(MakeMID, SaveMID);
			FB.Connect(FB.Pin(MakeMID, TEXT("ReturnValue")), FB.Pin(SaveMID, TEXT("SurfaceMID")));

			FB.StepX();
			auto* SetCol = FB.AddCall(UMaterialInstanceDynamic::StaticClass(), TEXT("SetVectorParameterValue"));
			FB.LinkExec(SaveMID, SetCol);
			FB.Connect(FB.Pin(MakeMID, TEXT("ReturnValue")), FB.Pin(SetCol, TEXT("self")));
			FB.Pin(SetCol, TEXT("ParameterName"))->DefaultValue = TEXT("PortalColor");
			FB.Pin(SetCol, TEXT("Value"))->DefaultValue = ColorStr;

			FB.StepX();
			auto* SetTex = FB.AddCall(UMaterialInstanceDynamic::StaticClass(), TEXT("SetTextureParameterValue"));
			FB.LinkExec(SetCol, SetTex);
			FB.Connect(FB.Pin(MakeMID, TEXT("ReturnValue")), FB.Pin(SetTex, TEXT("self")));
			FB.Pin(SetTex, TEXT("ParameterName"))->DefaultValue = TEXT("PortalRenderTarget");
			FB.Pin(SetTex, TEXT("Value"))->DefaultObject = DisplayRT;

			FB.StepX();
			auto* SetUseRT = FB.AddCall(UMaterialInstanceDynamic::StaticClass(), TEXT("SetScalarParameterValue"));
			FB.LinkExec(SetTex, SetUseRT);
			FB.Connect(FB.Pin(MakeMID, TEXT("ReturnValue")), FB.Pin(SetUseRT, TEXT("self")));
			FB.Pin(SetUseRT, TEXT("ParameterName"))->DefaultValue = TEXT("UseRenderTarget");
			FB.Connect(FB.Pin(UseRTFloat, TEXT("ReturnValue")), FB.Pin(SetUseRT, TEXT("Value")));
		};

		// 橙门：自身 PortalCamera 拍入 RT_PortalOrange，门面显示 RT_PortalBlue
		WireColorBranch(FB.Pin(Br, TEXT("then")), MatOrange, TEXT("(R=1.0,G=0.36,B=0.02,A=1.0)"), RTOrange, RTBlue, -180);
		// 蓝门：自身 PortalCamera 拍入 RT_PortalBlue，门面显示 RT_PortalOrange
		WireColorBranch(FB.Pin(Br, TEXT("else")), MatBlue, TEXT("(R=0.04,G=0.58,B=1.0,A=1.0)"), RTBlue, RTOrange, 220);

		PBuilder.ErrorCount += FB.ErrorCount;
	}

	// RepNotify 函数：OnRep_bIsOrange / OnRep_LinkedPortal / OnRep_PortalScale -> ApplyPortalVisuals()
	for (FName RepFn : {TEXT("OnRep_bIsOrange"), TEXT("OnRep_LinkedPortal"), TEXT("OnRep_PortalScale")})
	{
		UK2Node_FunctionEntry* Entry = nullptr;
		UEdGraph* G = AddFunctionGraphWithEntry(BP_Portal, RepFn, Entry);
		FBPBuilder FB(BP_Portal, G);
		FB.SetPos(260, 0);
		FB.LinkExec(Entry, FB.AddSelfCall(TEXT("ApplyPortalVisuals")));
		PBuilder.ErrorCount += FB.ErrorCount;
	}

	// BP_PortalActor EventGraph
	{
		// 1. BeginPlay -> ApplyPortalVisuals
		PBuilder.SetPos(0, -320);
		auto* BeginPlay = PBuilder.AddEvent(AActor::StaticClass(), TEXT("ReceiveBeginPlay"));
		PBuilder.StepX();
		PBuilder.LinkExec(BeginPlay, PBuilder.AddSelfCall(TEXT("ApplyPortalVisuals")));

		// 2. EndPlay (Server) -> 恢复所有仍受本门保护玩家的受击开关，防止任何无敌残留
		PBuilder.SetPos(0, -560);
		auto* EndPlay = PBuilder.AddEvent(AActor::StaticClass(), TEXT("ReceiveEndPlay"));
		PBuilder.StepX();
		auto* BrEndAuth = PBuilder.AddBranch();
		PBuilder.LinkExec(EndPlay, BrEndAuth);
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddCall(AActor::StaticClass(), TEXT("HasAuthority")), TEXT("ReturnValue")), PBuilder.Pin(BrEndAuth, TEXT("Condition")));
		PBuilder.Connect(PBuilder.Pin(BrEndAuth, TEXT("then")), PBuilder.ExecIn(PBuilder.AddSelfCall(TEXT("EndFallProtection"))));

		// 3. ReceiveTick -> 实时门内透视渲染（安全前置镜头，无需 GlobalClipPlane 绝不穿岩！）
		PBuilder.SetPos(0, -1080);
		auto* EvTick = PBuilder.AddEvent(AActor::StaticClass(), TEXT("ReceiveTick"));
		PBuilder.StepX();
		auto* ValidLinkTick = PBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("LinkedPortal")), TEXT("LinkedPortal")), PBuilder.Pin(ValidLinkTick, TEXT("Object")));
		auto* CanCapture = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("EnableSceneCapture")), TEXT("EnableSceneCapture")), PBuilder.Pin(CanCapture, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(ValidLinkTick, TEXT("ReturnValue")), PBuilder.Pin(CanCapture, TEXT("B")));
		auto* BrCap = PBuilder.AddBranch();
		PBuilder.LinkExec(EvTick, BrCap);
		PBuilder.Connect(PBuilder.Pin(CanCapture, TEXT("ReturnValue")), PBuilder.Pin(BrCap, TEXT("Condition")));

		// Else：另一扇门失效时，自动关闭透视切回纯能量面
		{
			auto* ValidSurf = PBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
			PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("SurfaceMID")), TEXT("SurfaceMID")), PBuilder.Pin(ValidSurf, TEXT("Object")));
			auto* BrSurf = PBuilder.AddBranch();
			PBuilder.Connect(PBuilder.Pin(BrCap, TEXT("else")), PBuilder.ExecIn(BrSurf));
			PBuilder.Connect(PBuilder.Pin(ValidSurf, TEXT("ReturnValue")), PBuilder.Pin(BrSurf, TEXT("Condition")));
			auto* SetOff = PBuilder.AddCall(UMaterialInstanceDynamic::StaticClass(), TEXT("SetScalarParameterValue"));
			PBuilder.Connect(PBuilder.Pin(BrSurf, TEXT("then")), PBuilder.ExecIn(SetOff));
			PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("SurfaceMID")), TEXT("SurfaceMID")), PBuilder.Pin(SetOff, TEXT("self")));
			PBuilder.Pin(SetOff, TEXT("ParameterName"))->DefaultValue = TEXT("UseRenderTarget");
			PBuilder.Pin(SetOff, TEXT("Value"))->DefaultValue = TEXT("0.0");
		}

		// Then：取本地 PlayerCameraManager(0)
		PBuilder.StepX();
		auto* GetCamMgr = PBuilder.AddCall(UGameplayStatics::StaticClass(), TEXT("GetPlayerCameraManager"));
		PBuilder.Pin(GetCamMgr, TEXT("PlayerIndex"))->DefaultValue = TEXT("0");
		auto* ValidCam = PBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		PBuilder.Connect(PBuilder.Pin(GetCamMgr, TEXT("ReturnValue")), PBuilder.Pin(ValidCam, TEXT("Object")));
		auto* BrCam = PBuilder.AddBranch();
		PBuilder.Connect(PBuilder.Pin(BrCap, TEXT("then")), PBuilder.ExecIn(BrCam));
		PBuilder.Connect(PBuilder.Pin(ValidCam, TEXT("ReturnValue")), PBuilder.Pin(BrCam, TEXT("Condition")));

		// 距离 (< 6000 cm) 与正面可见性裁剪 (Dot(CamLoc - SelfLoc, SelfFwd) > -80)
		PBuilder.StepX();
		auto* GetCamLoc = PBuilder.AddCall(APlayerCameraManager::StaticClass(), TEXT("GetCameraLocation"));
		PBuilder.Connect(PBuilder.Pin(GetCamMgr, TEXT("ReturnValue")), PBuilder.Pin(GetCamLoc, TEXT("self")));
		auto* GetCamRot = PBuilder.AddCall(APlayerCameraManager::StaticClass(), TEXT("GetCameraRotation"));
		PBuilder.Connect(PBuilder.Pin(GetCamMgr, TEXT("ReturnValue")), PBuilder.Pin(GetCamRot, TEXT("self")));
		auto* GetCamFOV = PBuilder.AddCall(APlayerCameraManager::StaticClass(), TEXT("GetFOVAngle"));
		PBuilder.Connect(PBuilder.Pin(GetCamMgr, TEXT("ReturnValue")), PBuilder.Pin(GetCamFOV, TEXT("self")));

		auto* SelfLoc = PBuilder.AddCall(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
		auto* SelfRot = PBuilder.AddCall(AActor::StaticClass(), TEXT("K2_GetActorRotation"));
		auto* SelfFwd = PBuilder.AddCall(AActor::StaticClass(), TEXT("GetActorForwardVector"));

		auto* DeltaVec = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Subtract_VectorVector"));
		PBuilder.Connect(PBuilder.Pin(GetCamLoc, TEXT("ReturnValue")), PBuilder.Pin(DeltaVec, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(SelfLoc, TEXT("ReturnValue")), PBuilder.Pin(DeltaVec, TEXT("B")));

		auto* DistVal = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("VSize"));
		PBuilder.Connect(PBuilder.Pin(DeltaVec, TEXT("ReturnValue")), PBuilder.Pin(DistVal, TEXT("A")));
		auto* DistOk = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Less_FloatFloat"));
		PBuilder.Connect(PBuilder.Pin(DistVal, TEXT("ReturnValue")), PBuilder.Pin(DistOk, TEXT("A")));
		PBuilder.Pin(DistOk, TEXT("B"))->DefaultValue = TEXT("6000.0");

		auto* FrontDot = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Dot_VectorVector"));
		PBuilder.Connect(PBuilder.Pin(DeltaVec, TEXT("ReturnValue")), PBuilder.Pin(FrontDot, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(SelfFwd, TEXT("ReturnValue")), PBuilder.Pin(FrontDot, TEXT("B")));
		auto* FrontOk = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Greater_FloatFloat"));
		PBuilder.Connect(PBuilder.Pin(FrontDot, TEXT("ReturnValue")), PBuilder.Pin(FrontOk, TEXT("A")));
		PBuilder.Pin(FrontOk, TEXT("B"))->DefaultValue = TEXT("-80.0");

		auto* ShouldCap = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
		PBuilder.Connect(PBuilder.Pin(DistOk, TEXT("ReturnValue")), PBuilder.Pin(ShouldCap, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(FrontOk, TEXT("ReturnValue")), PBuilder.Pin(ShouldCap, TEXT("B")));

		auto* BrCull = PBuilder.AddBranch();
		PBuilder.Connect(PBuilder.Pin(BrCam, TEXT("then")), PBuilder.ExecIn(BrCull));
		PBuilder.Connect(PBuilder.Pin(ShouldCap, TEXT("ReturnValue")), PBuilder.Pin(BrCull, TEXT("Condition")));

		// 计算虚拟镜头位置 = Linked.Loc + Linked.Fwd * 18.0（始终位于出口岩壁外侧！）
		PBuilder.StepX();
		auto* GetLinkedTick = PBuilder.AddGetSelfVar(TEXT("LinkedPortal"));
		auto* LinkLoc = PBuilder.AddCall(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
		PBuilder.Connect(PBuilder.Pin(GetLinkedTick, TEXT("LinkedPortal")), PBuilder.Pin(LinkLoc, TEXT("self")));
		auto* LinkRot = PBuilder.AddCall(AActor::StaticClass(), TEXT("K2_GetActorRotation"));
		PBuilder.Connect(PBuilder.Pin(GetLinkedTick, TEXT("LinkedPortal")), PBuilder.Pin(LinkRot, TEXT("self")));
		auto* LinkFwd = PBuilder.AddCall(AActor::StaticClass(), TEXT("GetActorForwardVector"));
		PBuilder.Connect(PBuilder.Pin(GetLinkedTick, TEXT("LinkedPortal")), PBuilder.Pin(LinkFwd, TEXT("self")));

		auto* MulCamOff = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Multiply_VectorFloat"));
		PBuilder.Connect(PBuilder.Pin(LinkFwd, TEXT("ReturnValue")), PBuilder.Pin(MulCamOff, TEXT("A")));
		PBuilder.Pin(MulCamOff, TEXT("B"))->DefaultValue = TEXT("18.0");
		auto* VirtCamLoc = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Add_VectorVector"));
		PBuilder.Connect(PBuilder.Pin(LinkLoc, TEXT("ReturnValue")), PBuilder.Pin(VirtCamLoc, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(MulCamOff, TEXT("ReturnValue")), PBuilder.Pin(VirtCamLoc, TEXT("B")));

		// 计算虚拟镜头朝向：Compose(Compose(MakeRelative(CamRotTf, SelfRotTf), FlipZ180Tf), LinkedRotTf)
		auto* TfCam = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
		PBuilder.Connect(PBuilder.Pin(GetCamRot, TEXT("ReturnValue")), PBuilder.Pin(TfCam, TEXT("Rotation")));
		auto* TfSelf = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
		PBuilder.Connect(PBuilder.Pin(SelfRot, TEXT("ReturnValue")), PBuilder.Pin(TfSelf, TEXT("Rotation")));
		auto* TfLinked = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
		PBuilder.Connect(PBuilder.Pin(LinkRot, TEXT("ReturnValue")), PBuilder.Pin(TfLinked, TEXT("Rotation")));
		auto* FlipRot = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeRotator"));
		PBuilder.Pin(FlipRot, TEXT("Roll"))->DefaultValue = TEXT("0.0");
		PBuilder.Pin(FlipRot, TEXT("Pitch"))->DefaultValue = TEXT("0.0");
		PBuilder.Pin(FlipRot, TEXT("Yaw"))->DefaultValue = TEXT("180.0");
		auto* TfFlip = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
		PBuilder.Connect(PBuilder.Pin(FlipRot, TEXT("ReturnValue")), PBuilder.Pin(TfFlip, TEXT("Rotation")));

		auto* TfCamInSelf = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeRelativeTransform"));
		PBuilder.Connect(PBuilder.Pin(TfCam, TEXT("ReturnValue")), PBuilder.Pin(TfCamInSelf, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(TfSelf, TEXT("ReturnValue")), PBuilder.Pin(TfCamInSelf, TEXT("RelativeTo")));

		auto* TfCamInLinked = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("ComposeTransforms"));
		PBuilder.Connect(PBuilder.Pin(TfCamInSelf, TEXT("ReturnValue")), PBuilder.Pin(TfCamInLinked, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(TfFlip, TEXT("ReturnValue")), PBuilder.Pin(TfCamInLinked, TEXT("B")));

		auto* TfVirtWorld = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("ComposeTransforms"));
		PBuilder.Connect(PBuilder.Pin(TfCamInLinked, TEXT("ReturnValue")), PBuilder.Pin(TfVirtWorld, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(TfLinked, TEXT("ReturnValue")), PBuilder.Pin(TfVirtWorld, TEXT("B")));

		auto* BrkVirt = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BreakTransform"));
		PBuilder.Connect(PBuilder.Pin(TfVirtWorld, TEXT("ReturnValue")), PBuilder.Pin(BrkVirt, TEXT("InTransform")));

		// 定位 LinkedPortal->PortalCamera、同步 FOV 并主动触发单帧 CaptureScene()
		PBuilder.StepX();
		auto* GetLinkedCam = PBuilder.AddGetExtVar(BP_Portal->GeneratedClass, TEXT("PortalCamera"));
		PBuilder.Connect(PBuilder.Pin(GetLinkedTick, TEXT("LinkedPortal")), PBuilder.Pin(GetLinkedCam, TEXT("self")));

		auto* SetCamTf = PBuilder.AddCall(USceneComponent::StaticClass(), TEXT("K2_SetWorldLocationAndRotation"));
		PBuilder.Connect(PBuilder.Pin(BrCull, TEXT("then")), PBuilder.ExecIn(SetCamTf));
		PBuilder.Connect(PBuilder.Pin(GetLinkedCam, TEXT("PortalCamera")), PBuilder.Pin(SetCamTf, TEXT("self")));
		PBuilder.Connect(PBuilder.Pin(VirtCamLoc, TEXT("ReturnValue")), PBuilder.Pin(SetCamTf, TEXT("NewLocation")));
		PBuilder.Connect(PBuilder.Pin(BrkVirt, TEXT("Rotation")), PBuilder.Pin(SetCamTf, TEXT("NewRotation")));
		PBuilder.Pin(SetCamTf, TEXT("bSweep"))->DefaultValue = TEXT("false");
		PBuilder.Pin(SetCamTf, TEXT("bTeleport"))->DefaultValue = TEXT("true");

		PBuilder.StepX();
		auto* SetCamFOV = PBuilder.AddSetExtVar(USceneCaptureComponent2D::StaticClass(), TEXT("FOVAngle"));
		PBuilder.LinkExec(SetCamTf, SetCamFOV);
		PBuilder.Connect(PBuilder.Pin(GetLinkedCam, TEXT("PortalCamera")), PBuilder.Pin(SetCamFOV, TEXT("self")));
		PBuilder.Connect(PBuilder.Pin(GetCamFOV, TEXT("ReturnValue")), PBuilder.Pin(SetCamFOV, TEXT("FOVAngle")));

		PBuilder.StepX();
		auto* CapNow = PBuilder.AddCall(USceneCaptureComponent2D::StaticClass(), TEXT("CaptureScene"));
		PBuilder.LinkExec(SetCamFOV, CapNow);
		PBuilder.Connect(PBuilder.Pin(GetLinkedCam, TEXT("PortalCamera")), PBuilder.Pin(CapNow, TEXT("self")));

		// 4. Multicast_OnTeleportFX(EnterLoc, ExitLoc) -> 传送音效 + 虫洞粒子特效（入口+出口）
		PBuilder.SetPos(320, 720);
		auto* PlayEnterSfx = PBuilder.AddCall(UGameplayStatics::StaticClass(), TEXT("PlaySoundAtLocation"));
		PBuilder.LinkExec(EvTeleportFX, PlayEnterSfx);
		PBuilder.Pin(PlayEnterSfx, TEXT("Sound"))->DefaultObject = SfxTeleport;
		PBuilder.Connect(PBuilder.Pin(EvTeleportFX, TEXT("EnterLoc")), PBuilder.Pin(PlayEnterSfx, TEXT("Location")));
		PBuilder.Pin(PlayEnterSfx, TEXT("VolumeMultiplier"))->DefaultValue = TEXT("1.0");
		PBuilder.Pin(PlayEnterSfx, TEXT("PitchMultiplier"))->DefaultValue = TEXT("1.0");

		PBuilder.StepX();
		auto* PlayExitSfx = PBuilder.AddCall(UGameplayStatics::StaticClass(), TEXT("PlaySoundAtLocation"));
		PBuilder.LinkExec(PlayEnterSfx, PlayExitSfx);
		PBuilder.Pin(PlayExitSfx, TEXT("Sound"))->DefaultObject = SfxTeleport;
		PBuilder.Connect(PBuilder.Pin(EvTeleportFX, TEXT("ExitLoc")), PBuilder.Pin(PlayExitSfx, TEXT("Location")));
		PBuilder.Pin(PlayExitSfx, TEXT("VolumeMultiplier"))->DefaultValue = TEXT("1.0");
		PBuilder.Pin(PlayExitSfx, TEXT("PitchMultiplier"))->DefaultValue = TEXT("1.12");

		PBuilder.StepX();
		auto* SpawnEnterVfx = PBuilder.AddCall(UGameplayStatics::StaticClass(), TEXT("SpawnEmitterAtLocation"));
		PBuilder.LinkExec(PlayExitSfx, SpawnEnterVfx);
		PBuilder.Pin(SpawnEnterVfx, TEXT("EmitterTemplate"))->DefaultObject = VfxTeleport;
		PBuilder.Connect(PBuilder.Pin(EvTeleportFX, TEXT("EnterLoc")), PBuilder.Pin(SpawnEnterVfx, TEXT("Location")));
		PBuilder.Pin(SpawnEnterVfx, TEXT("Scale"))->DefaultValue = TEXT("1.5,1.5,1.5");
		PBuilder.Pin(SpawnEnterVfx, TEXT("bAutoDestroy"))->DefaultValue = TEXT("true");

		PBuilder.StepX();
		auto* SpawnExitVfx = PBuilder.AddCall(UGameplayStatics::StaticClass(), TEXT("SpawnEmitterAtLocation"));
		PBuilder.LinkExec(SpawnEnterVfx, SpawnExitVfx);
		PBuilder.Pin(SpawnExitVfx, TEXT("EmitterTemplate"))->DefaultObject = VfxTeleport;
		PBuilder.Connect(PBuilder.Pin(EvTeleportFX, TEXT("ExitLoc")), PBuilder.Pin(SpawnExitVfx, TEXT("Location")));
		PBuilder.Pin(SpawnExitVfx, TEXT("Scale"))->DefaultValue = TEXT("1.5,1.5,1.5");
		PBuilder.Pin(SpawnExitVfx, TEXT("bAutoDestroy"))->DefaultValue = TEXT("true");

		// 5. EndFallProtection + Internal_RestoreFallStep（安全还原所有穿门保护玩家的受击状态）
		PBuilder.SetPos(320, 1120);
		auto* ResetRestoreIdx = PBuilder.AddSetSelfVar(TEXT("RestoreIdx"));
		PBuilder.Pin(ResetRestoreIdx, TEXT("RestoreIdx"))->DefaultValue = TEXT("0");
		PBuilder.LinkExec(EvEndFallProt, ResetRestoreIdx);
		PBuilder.LinkExec(ResetRestoreIdx, PBuilder.AddSelfCall(TEXT("Internal_RestoreFallStep")));

		PBuilder.SetPos(320, 1380);
		auto* GetProtArr = PBuilder.AddGetSelfVar(TEXT("ProtectedPlayers"));
		auto* ProtLen = PBuilder.AddArrayCall(TEXT("Array_Length"));
		PBuilder.Connect(PBuilder.Pin(GetProtArr, TEXT("ProtectedPlayers")), ProtLen->GetTargetArrayPin());
		ProtLen->NotifyPinConnectionListChanged(ProtLen->GetTargetArrayPin());
		auto* GetRIdx = PBuilder.AddGetSelfVar(TEXT("RestoreIdx"));
		auto* LessRLen = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Less_IntInt"));
		PBuilder.Connect(PBuilder.Pin(GetRIdx, TEXT("RestoreIdx")), PBuilder.Pin(LessRLen, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(ProtLen, TEXT("ReturnValue")), PBuilder.Pin(LessRLen, TEXT("B")));
		auto* BrRLoop = PBuilder.AddBranch();
		PBuilder.LinkExec(EvRestoreStep, BrRLoop);
		PBuilder.Connect(PBuilder.Pin(LessRLen, TEXT("ReturnValue")), PBuilder.Pin(BrRLoop, TEXT("Condition")));

		// 循环结束（else）-> Clear ProtectedPlayers
		auto* ArrClr = PBuilder.AddArrayCall(TEXT("Array_Clear"));
		PBuilder.Connect(PBuilder.Pin(BrRLoop, TEXT("else")), PBuilder.ExecIn(ArrClr));
		PBuilder.Connect(PBuilder.Pin(GetProtArr, TEXT("ProtectedPlayers")), ArrClr->GetTargetArrayPin());
		ArrClr->NotifyPinConnectionListChanged(ArrClr->GetTargetArrayPin());

		// 循环体（then）-> 若玩家与 HealthComponent 有效则 SetCanTakeDamage(true)，递增并继续
		PBuilder.StepX();
		auto* ProtGet = PBuilder.AddArrayCall(TEXT("Array_Get"));
		PBuilder.Connect(PBuilder.Pin(GetProtArr, TEXT("ProtectedPlayers")), ProtGet->GetTargetArrayPin());
		ProtGet->NotifyPinConnectionListChanged(ProtGet->GetTargetArrayPin());
		PBuilder.Connect(PBuilder.Pin(GetRIdx, TEXT("RestoreIdx")), PBuilder.Pin(ProtGet, TEXT("Index")));

		auto* IsProtPValid = PBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		PBuilder.Connect(PBuilder.Pin(ProtGet, TEXT("Item")), PBuilder.Pin(IsProtPValid, TEXT("Object")));
		auto* BrProtP = PBuilder.AddBranch();
		PBuilder.Connect(PBuilder.Pin(BrRLoop, TEXT("then")), PBuilder.ExecIn(BrProtP));
		PBuilder.Connect(PBuilder.Pin(IsProtPValid, TEXT("ReturnValue")), PBuilder.Pin(BrProtP, TEXT("Condition")));

		PBuilder.StepX();
		auto* GetHealthR = PBuilder.AddGetExtVar(ClsPlayerChar, TEXT("HealthComponent"));
		PBuilder.Connect(PBuilder.Pin(ProtGet, TEXT("Item")), PBuilder.Pin(GetHealthR, TEXT("self")));
		auto* IsHealthRValid = PBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		PBuilder.Connect(PBuilder.Pin(GetHealthR, TEXT("HealthComponent")), PBuilder.Pin(IsHealthRValid, TEXT("Object")));
		auto* BrHealthR = PBuilder.AddBranch();
		PBuilder.Connect(PBuilder.Pin(BrProtP, TEXT("then")), PBuilder.ExecIn(BrHealthR));
		PBuilder.Connect(PBuilder.Pin(IsHealthRValid, TEXT("ReturnValue")), PBuilder.Pin(BrHealthR, TEXT("Condition")));

		PBuilder.StepX();
		auto* RestoreDmg = PBuilder.AddCall(ClsHealthBase, TEXT("SetCanTakeDamage"));
		PBuilder.Connect(PBuilder.Pin(BrHealthR, TEXT("then")), PBuilder.ExecIn(RestoreDmg));
		PBuilder.Connect(PBuilder.Pin(GetHealthR, TEXT("HealthComponent")), PBuilder.Pin(RestoreDmg, TEXT("self")));
		PBuilder.Pin(RestoreDmg, TEXT("canTakeDamage"))->DefaultValue = TEXT("true");

		PBuilder.StepX();
		auto* AddR1 = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		PBuilder.Connect(PBuilder.Pin(GetRIdx, TEXT("RestoreIdx")), PBuilder.Pin(AddR1, TEXT("A")));
		PBuilder.Pin(AddR1, TEXT("B"))->DefaultValue = TEXT("1");
		auto* SetNextR = PBuilder.AddSetSelfVar(TEXT("RestoreIdx"));
		PBuilder.LinkExec(RestoreDmg, SetNextR);
		PBuilder.Connect(PBuilder.Pin(BrProtP, TEXT("else")), PBuilder.ExecIn(SetNextR));
		PBuilder.Connect(PBuilder.Pin(BrHealthR, TEXT("else")), PBuilder.ExecIn(SetNextR));
		PBuilder.Connect(PBuilder.Pin(AddR1, TEXT("ReturnValue")), PBuilder.Pin(SetNextR, TEXT("RestoreIdx")));
		PBuilder.LinkExec(SetNextR, PBuilder.AddSelfCall(TEXT("Internal_RestoreFallStep")));

		// 6. GrantFallProtection(TargetPlayer)：跨门连跳自动续杯，绝不覆盖外部沙盒无敌！
		PBuilder.SetPos(320, 1720);
		auto* DurGt0 = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Greater_FloatFloat"));
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("FallImmunityDuration")), TEXT("FallImmunityDuration")), PBuilder.Pin(DurGt0, TEXT("A")));
		PBuilder.Pin(DurGt0, TEXT("B"))->DefaultValue = TEXT("0.0");
		auto* BrDur = PBuilder.AddBranch();
		PBuilder.LinkExec(EvGrantFallProt, BrDur);
		PBuilder.Connect(PBuilder.Pin(DurGt0, TEXT("ReturnValue")), PBuilder.Pin(BrDur, TEXT("Condition")));

		// 若对侧门当前正持有该玩家的保护记录，先移除并接管，防止对侧旧计时器提前取消保护
		PBuilder.StepX();
		auto* GetLinkProt = PBuilder.AddGetExtVar(BP_Portal->GeneratedClass, TEXT("ProtectedPlayers"));
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("LinkedPortal")), TEXT("LinkedPortal")), PBuilder.Pin(GetLinkProt, TEXT("self")));
		auto* RemoveFromLink = PBuilder.AddArrayCall(TEXT("Array_RemoveItem"));
		PBuilder.Connect(PBuilder.Pin(BrDur, TEXT("then")), PBuilder.ExecIn(RemoveFromLink));
		PBuilder.Connect(PBuilder.Pin(GetLinkProt, TEXT("ProtectedPlayers")), RemoveFromLink->GetTargetArrayPin());
		RemoveFromLink->NotifyPinConnectionListChanged(RemoveFromLink->GetTargetArrayPin());
		PBuilder.Connect(PBuilder.Pin(EvGrantFallProt, TEXT("TargetPlayer")), PBuilder.Pin(RemoveFromLink, TEXT("Item")));

		PBuilder.StepX();
		auto* GetHealthG = PBuilder.AddGetExtVar(ClsPlayerChar, TEXT("HealthComponent"));
		PBuilder.Connect(PBuilder.Pin(EvGrantFallProt, TEXT("TargetPlayer")), PBuilder.Pin(GetHealthG, TEXT("self")));
		auto* ValidHealthG = PBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		PBuilder.Connect(PBuilder.Pin(GetHealthG, TEXT("HealthComponent")), PBuilder.Pin(ValidHealthG, TEXT("Object")));
		auto* BrHealthG = PBuilder.AddBranch();
		PBuilder.LinkExec(RemoveFromLink, BrHealthG);
		PBuilder.Connect(PBuilder.Pin(ValidHealthG, TEXT("ReturnValue")), PBuilder.Pin(BrHealthG, TEXT("Condition")));

		// 判定：GetCanTakeDamage() || AlreadyInSelf || RemovedFromLinked
		PBuilder.StepX();
		auto* CanTakeNow = PBuilder.AddCall(ClsHealthBase, TEXT("GetCanTakeDamage"));
		PBuilder.Connect(PBuilder.Pin(GetHealthG, TEXT("HealthComponent")), PBuilder.Pin(CanTakeNow, TEXT("self")));

		auto* InSelfProt = PBuilder.AddArrayCall(TEXT("Array_Contains"));
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("ProtectedPlayers")), TEXT("ProtectedPlayers")), InSelfProt->GetTargetArrayPin());
		InSelfProt->NotifyPinConnectionListChanged(InSelfProt->GetTargetArrayPin());
		PBuilder.Connect(PBuilder.Pin(EvGrantFallProt, TEXT("TargetPlayer")), PBuilder.Pin(InSelfProt, TEXT("ItemToFind")));

		auto* OrProt1 = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanOR"));
		PBuilder.Connect(PBuilder.Pin(CanTakeNow, TEXT("ReturnValue")), PBuilder.Pin(OrProt1, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(InSelfProt, TEXT("ReturnValue")), PBuilder.Pin(OrProt1, TEXT("B")));
		auto* OrProt2 = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanOR"));
		PBuilder.Connect(PBuilder.Pin(OrProt1, TEXT("ReturnValue")), PBuilder.Pin(OrProt2, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(RemoveFromLink, TEXT("ReturnValue")), PBuilder.Pin(OrProt2, TEXT("B")));

		auto* BrShouldProt = PBuilder.AddBranch();
		PBuilder.Connect(PBuilder.Pin(BrHealthG, TEXT("then")), PBuilder.ExecIn(BrShouldProt));
		PBuilder.Connect(PBuilder.Pin(OrProt2, TEXT("ReturnValue")), PBuilder.Pin(BrShouldProt, TEXT("Condition")));

		// 仅当不是外部沙盒无敌时：SetCanTakeDamage(false) + AddUnique + K2_SetTimer(EndFallProtection)
		PBuilder.StepX();
		auto* DisableDmg = PBuilder.AddCall(ClsHealthBase, TEXT("SetCanTakeDamage"));
		PBuilder.Connect(PBuilder.Pin(BrShouldProt, TEXT("then")), PBuilder.ExecIn(DisableDmg));
		PBuilder.Connect(PBuilder.Pin(GetHealthG, TEXT("HealthComponent")), PBuilder.Pin(DisableDmg, TEXT("self")));
		PBuilder.Pin(DisableDmg, TEXT("canTakeDamage"))->DefaultValue = TEXT("false");

		PBuilder.StepX();
		auto* AddUniqueProt = PBuilder.AddArrayCall(TEXT("Array_AddUnique"));
		PBuilder.LinkExec(DisableDmg, AddUniqueProt);
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("ProtectedPlayers")), TEXT("ProtectedPlayers")), AddUniqueProt->GetTargetArrayPin());
		AddUniqueProt->NotifyPinConnectionListChanged(AddUniqueProt->GetTargetArrayPin());
		PBuilder.Connect(PBuilder.Pin(EvGrantFallProt, TEXT("TargetPlayer")), PBuilder.Pin(AddUniqueProt, TEXT("NewItem")));

		PBuilder.StepX();
		auto* SetProtTimer = PBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"));
		PBuilder.LinkExec(AddUniqueProt, SetProtTimer);
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddSelf(), TEXT("self")), PBuilder.Pin(SetProtTimer, TEXT("Object")));
		PBuilder.Pin(SetProtTimer, TEXT("FunctionName"))->DefaultValue = TEXT("EndFallProtection");
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("FallImmunityDuration")), TEXT("FallImmunityDuration")), PBuilder.Pin(SetProtTimer, TEXT("Time")));
		PBuilder.Pin(SetProtTimer, TEXT("bLooping"))->DefaultValue = TEXT("false");

		// 7. Overlap Teleport（权威服务器执行：防抖冷却 + 动量守恒传送 + 穿门缓冲保护 + 广播特效音效）
		PBuilder.SetPos(0, 120);
		auto* EvOverlap = PBuilder.AddEvent(AActor::StaticClass(), TEXT("ReceiveActorBeginOverlap"));

		PBuilder.StepX();
		auto* HasAuth = PBuilder.AddCall(AActor::StaticClass(), TEXT("HasAuthority"));
		auto* BrAuth = PBuilder.AddBranch();
		PBuilder.LinkExec(EvOverlap, BrAuth);
		PBuilder.Connect(PBuilder.Pin(HasAuth, TEXT("ReturnValue")), PBuilder.Pin(BrAuth, TEXT("Condition")));

		PBuilder.StepX();
		auto* GetLinked1 = PBuilder.AddGetSelfVar(TEXT("LinkedPortal"));
		auto* IsValidLinked = PBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		auto* BrLinked = PBuilder.AddBranch();
		PBuilder.Connect(PBuilder.Pin(BrAuth, TEXT("then")), PBuilder.ExecIn(BrLinked));
		PBuilder.Connect(PBuilder.Pin(GetLinked1, TEXT("LinkedPortal")), PBuilder.Pin(IsValidLinked, TEXT("Object")));
		PBuilder.Connect(PBuilder.Pin(IsValidLinked, TEXT("ReturnValue")), PBuilder.Pin(BrLinked, TEXT("Condition")));

		PBuilder.StepX();
		auto* CastPlayer = PBuilder.AddCast(ClsPlayerChar);
		PBuilder.Connect(PBuilder.Pin(BrLinked, TEXT("then")), PBuilder.ExecIn(CastPlayer));
		PBuilder.Connect(PBuilder.Pin(EvOverlap, TEXT("OtherActor")), CastPlayer->GetCastSourcePin());

		// 冷却校验：!(Player == LastTeleportedActor && (Now - LastTeleportTime) < TeleportCooldown)
		PBuilder.StepX();
		auto* GetNow = PBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("GetGameTimeInSeconds"));
		auto* GetLastActor = PBuilder.AddGetSelfVar(TEXT("LastTeleportedActor"));
		auto* EqActor = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ObjectObject"));
		PBuilder.Connect(CastPlayer->GetCastResultPin(), PBuilder.Pin(EqActor, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(GetLastActor, TEXT("LastTeleportedActor")), PBuilder.Pin(EqActor, TEXT("B")));

		auto* GetLastTime = PBuilder.AddGetSelfVar(TEXT("LastTeleportTime"));
		auto* SubTime = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Subtract_FloatFloat"));
		PBuilder.Connect(PBuilder.Pin(GetNow, TEXT("ReturnValue")), PBuilder.Pin(SubTime, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(GetLastTime, TEXT("LastTeleportTime")), PBuilder.Pin(SubTime, TEXT("B")));

		auto* GetCD = PBuilder.AddGetSelfVar(TEXT("TeleportCooldown"));
		auto* LessCD = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Less_FloatFloat"));
		PBuilder.Connect(PBuilder.Pin(SubTime, TEXT("ReturnValue")), PBuilder.Pin(LessCD, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(GetCD, TEXT("TeleportCooldown")), PBuilder.Pin(LessCD, TEXT("B")));

		auto* AndCD = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
		PBuilder.Connect(PBuilder.Pin(EqActor, TEXT("ReturnValue")), PBuilder.Pin(AndCD, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(LessCD, TEXT("ReturnValue")), PBuilder.Pin(AndCD, TEXT("B")));

		auto* BrCD = PBuilder.AddBranch();
		PBuilder.Connect(CastPlayer->GetValidCastPin(), PBuilder.ExecIn(BrCD));
		PBuilder.Connect(PBuilder.Pin(AndCD, TEXT("ReturnValue")), PBuilder.Pin(BrCD, TEXT("Condition")));

		// 不在冷却中（BrCD.else）：双方打时间戳
		PBuilder.StepX();
		auto* SetSelfActor = PBuilder.AddSetSelfVar(TEXT("LastTeleportedActor"));
		PBuilder.Connect(PBuilder.Pin(BrCD, TEXT("else")), PBuilder.ExecIn(SetSelfActor));
		PBuilder.Connect(CastPlayer->GetCastResultPin(), PBuilder.Pin(SetSelfActor, TEXT("LastTeleportedActor")));

		PBuilder.StepX();
		auto* SetSelfTime = PBuilder.AddSetSelfVar(TEXT("LastTeleportTime"));
		PBuilder.LinkExec(SetSelfActor, SetSelfTime);
		PBuilder.Connect(PBuilder.Pin(GetNow, TEXT("ReturnValue")), PBuilder.Pin(SetSelfTime, TEXT("LastTeleportTime")));

		PBuilder.StepX();
		auto* GetLinked2 = PBuilder.AddGetSelfVar(TEXT("LinkedPortal"));
		auto* SetLinkActor = PBuilder.AddSetExtVar(BP_Portal->GeneratedClass, TEXT("LastTeleportedActor"));
		PBuilder.LinkExec(SetSelfTime, SetLinkActor);
		PBuilder.Connect(PBuilder.Pin(GetLinked2, TEXT("LinkedPortal")), PBuilder.Pin(SetLinkActor, TEXT("self")));
		PBuilder.Connect(CastPlayer->GetCastResultPin(), PBuilder.Pin(SetLinkActor, TEXT("LastTeleportedActor")));

		PBuilder.StepX();
		auto* SetLinkTime = PBuilder.AddSetExtVar(BP_Portal->GeneratedClass, TEXT("LastTeleportTime"));
		PBuilder.LinkExec(SetLinkActor, SetLinkTime);
		PBuilder.Connect(PBuilder.Pin(GetLinked2, TEXT("LinkedPortal")), PBuilder.Pin(SetLinkTime, TEXT("self")));
		PBuilder.Connect(PBuilder.Pin(GetNow, TEXT("ReturnValue")), PBuilder.Pin(SetLinkTime, TEXT("LastTeleportTime")));

		// 计算出口位置 = ExitLoc + ExitNormal * PortalExitOffset + (0, 0, Max(0, ExitNormal.Z) * 55)
		PBuilder.StepX();
		auto* GetEnterLoc = PBuilder.AddCall(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
		auto* GetExitLoc = PBuilder.AddCall(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
		PBuilder.Connect(PBuilder.Pin(GetLinked2, TEXT("LinkedPortal")), PBuilder.Pin(GetExitLoc, TEXT("self")));

		auto* GetExitFwd = PBuilder.AddCall(AActor::StaticClass(), TEXT("GetActorForwardVector"));
		PBuilder.Connect(PBuilder.Pin(GetLinked2, TEXT("LinkedPortal")), PBuilder.Pin(GetExitFwd, TEXT("self")));

		auto* GetOffset = PBuilder.AddGetSelfVar(TEXT("PortalExitOffset"));
		auto* MulOffset = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Multiply_VectorFloat"));
		PBuilder.Connect(PBuilder.Pin(GetExitFwd, TEXT("ReturnValue")), PBuilder.Pin(MulOffset, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(GetOffset, TEXT("PortalExitOffset")), PBuilder.Pin(MulOffset, TEXT("B")));

		auto* AddLoc1 = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Add_VectorVector"));
		PBuilder.Connect(PBuilder.Pin(GetExitLoc, TEXT("ReturnValue")), PBuilder.Pin(AddLoc1, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(MulOffset, TEXT("ReturnValue")), PBuilder.Pin(AddLoc1, TEXT("B")));

		auto* BreakFwd = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BreakVector"));
		PBuilder.Connect(PBuilder.Pin(GetExitFwd, TEXT("ReturnValue")), PBuilder.Pin(BreakFwd, TEXT("InVec")));
		auto* MaxZ = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("FMax"));
		PBuilder.Connect(PBuilder.Pin(BreakFwd, TEXT("Z")), PBuilder.Pin(MaxZ, TEXT("A")));
		PBuilder.Pin(MaxZ, TEXT("B"))->DefaultValue = TEXT("0.0");
		auto* MulZ = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Multiply_FloatFloat"));
		PBuilder.Connect(PBuilder.Pin(MaxZ, TEXT("ReturnValue")), PBuilder.Pin(MulZ, TEXT("A")));
		PBuilder.Pin(MulZ, TEXT("B"))->DefaultValue = TEXT("55.0");
		auto* MakeZVec = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeVector"));
		PBuilder.Pin(MakeZVec, TEXT("X"))->DefaultValue = TEXT("0.0");
		PBuilder.Pin(MakeZVec, TEXT("Y"))->DefaultValue = TEXT("0.0");
		PBuilder.Connect(PBuilder.Pin(MulZ, TEXT("ReturnValue")), PBuilder.Pin(MakeZVec, TEXT("Z")));

		auto* AddLocFinal = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Add_VectorVector"));
		PBuilder.Connect(PBuilder.Pin(AddLoc1, TEXT("ReturnValue")), PBuilder.Pin(AddLocFinal, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(MakeZVec, TEXT("ReturnValue")), PBuilder.Pin(AddLocFinal, TEXT("B")));

		// 计算动量速度 = ExitNormal * Clamp(VSize(Player.GetVelocity()) * MomentumMultiplier, MinExitSpeed, MaxExitSpeed)
		auto* GetPlayerVel = PBuilder.AddCall(AActor::StaticClass(), TEXT("GetVelocity"));
		PBuilder.Connect(CastPlayer->GetCastResultPin(), PBuilder.Pin(GetPlayerVel, TEXT("self")));
		auto* SpeedNode = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("VSize"));
		PBuilder.Connect(PBuilder.Pin(GetPlayerVel, TEXT("ReturnValue")), PBuilder.Pin(SpeedNode, TEXT("A")));
		auto* GetMult = PBuilder.AddGetSelfVar(TEXT("MomentumMultiplier"));
		auto* MulSpeed = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Multiply_FloatFloat"));
		PBuilder.Connect(PBuilder.Pin(SpeedNode, TEXT("ReturnValue")), PBuilder.Pin(MulSpeed, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(GetMult, TEXT("MomentumMultiplier")), PBuilder.Pin(MulSpeed, TEXT("B")));
		auto* ClampSpeed = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("FClamp"));
		PBuilder.Connect(PBuilder.Pin(MulSpeed, TEXT("ReturnValue")), PBuilder.Pin(ClampSpeed, TEXT("Value")));
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("MinExitSpeed")), TEXT("MinExitSpeed")), PBuilder.Pin(ClampSpeed, TEXT("Min")));
		PBuilder.Connect(PBuilder.Pin(PBuilder.AddGetSelfVar(TEXT("MaxExitSpeed")), TEXT("MaxExitSpeed")), PBuilder.Pin(ClampSpeed, TEXT("Max")));

		auto* ExitVel = PBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Multiply_VectorFloat"));
		PBuilder.Connect(PBuilder.Pin(GetExitFwd, TEXT("ReturnValue")), PBuilder.Pin(ExitVel, TEXT("A")));
		PBuilder.Connect(PBuilder.Pin(ClampSpeed, TEXT("ReturnValue")), PBuilder.Pin(ExitVel, TEXT("B")));

		// 执行传送 + LaunchCharacter + 授予穿门摔落缓冲保护 + 广播音效粒子
		PBuilder.StepX();
		auto* SetLoc = PBuilder.AddCall(AActor::StaticClass(), TEXT("K2_SetActorLocation"));
		PBuilder.LinkExec(SetLinkTime, SetLoc);
		PBuilder.Connect(CastPlayer->GetCastResultPin(), PBuilder.Pin(SetLoc, TEXT("self")));
		PBuilder.Connect(PBuilder.Pin(AddLocFinal, TEXT("ReturnValue")), PBuilder.Pin(SetLoc, TEXT("NewLocation")));
		PBuilder.Pin(SetLoc, TEXT("bSweep"))->DefaultValue = TEXT("false");
		PBuilder.Pin(SetLoc, TEXT("bTeleport"))->DefaultValue = TEXT("true");

		PBuilder.StepX();
		auto* Launch = PBuilder.AddCall(ACharacter::StaticClass(), TEXT("LaunchCharacter"));
		PBuilder.LinkExec(SetLoc, Launch);
		PBuilder.Connect(CastPlayer->GetCastResultPin(), PBuilder.Pin(Launch, TEXT("self")));
		PBuilder.Connect(PBuilder.Pin(ExitVel, TEXT("ReturnValue")), PBuilder.Pin(Launch, TEXT("LaunchVelocity")));
		PBuilder.Pin(Launch, TEXT("bXYOverride"))->DefaultValue = TEXT("true");
		PBuilder.Pin(Launch, TEXT("bZOverride"))->DefaultValue = TEXT("true");

		PBuilder.StepX();
		auto* CallGrantProt = PBuilder.AddSelfCall(TEXT("GrantFallProtection"));
		PBuilder.LinkExec(Launch, CallGrantProt);
		PBuilder.Connect(CastPlayer->GetCastResultPin(), PBuilder.Pin(CallGrantProt, TEXT("TargetPlayer")));

		PBuilder.StepX();
		auto* CallTeleFX = PBuilder.AddSelfCall(TEXT("Multicast_OnTeleportFX"));
		PBuilder.LinkExec(CallGrantProt, CallTeleFX);
		PBuilder.Connect(PBuilder.Pin(GetEnterLoc, TEXT("ReturnValue")), PBuilder.Pin(CallTeleFX, TEXT("EnterLoc")));
		PBuilder.Connect(PBuilder.Pin(AddLocFinal, TEXT("ReturnValue")), PBuilder.Pin(CallTeleFX, TEXT("ExitLoc")));
	}

	if (!CompileAndVerifyBlueprint(BP_Portal, PBuilder.ErrorCount))
	{
		return false;
	}

	// =========================================================================
	// 6. 构建 BP_PortalGunController (修正枪身朝向与切枪显隐、发射音效特效、同步 v0.2 配表)
	// =========================================================================
	UBlueprint* BP_Ctrl = CreateCleanBlueprint(TEXT("/Game/CrossGameArsenal/Blueprints/BP_PortalGunController"), TEXT("BP_PortalGunController"), AActor::StaticClass());
	if (!BP_Ctrl)
	{
		return false;
	}
	if (AActor* CDO = Cast<AActor>(BP_Ctrl->GeneratedClass->GetDefaultObject()))
	{
		CDO->SetReplicates(true);
		CDO->bAlwaysRelevant = true;
		CDO->PrimaryActorTick.bCanEverTick = true;
		CDO->PrimaryActorTick.bStartWithTickEnabled = true;
	}

	// SCS 组件：Root -> FP_PortalGunMesh (OnlyOwnerSee), TP_PortalGunMesh (OwnerNoSee)
	{
		USimpleConstructionScript* SCS = BP_Ctrl->SimpleConstructionScript;
		USCS_Node* RootNode = SCS->CreateNode(USceneComponent::StaticClass(), TEXT("CtrlRoot"));
		SCS->AddNode(RootNode);

		USCS_Node* FPNode = SCS->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("FP_PortalGunMesh"));
		if (UStaticMeshComponent* Comp = Cast<UStaticMeshComponent>(FPNode->ComponentTemplate))
		{
			Comp->SetStaticMesh(MeshGun);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetCastShadow(false);
			Comp->SetOnlyOwnerSee(true);
			Comp->SetVisibility(false, false);
		}
		RootNode->AddChildNode(FPNode);

		USCS_Node* TPNode = SCS->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("TP_PortalGunMesh"));
		if (UStaticMeshComponent* Comp = Cast<UStaticMeshComponent>(TPNode->ComponentTemplate))
		{
			Comp->SetStaticMesh(MeshGun);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetOwnerNoSee(true);
			Comp->SetVisibility(false, false);
		}
		RootNode->AddChildNode(TPNode);
	}

	FBPBuilder CBuilder(BP_Ctrl, BP_Ctrl->UbergraphPages[0]);
	CBuilder.AddMemberVar(TEXT("OwnerChar"), PinObj(ClsPlayerChar), TEXT(""), CPF_Net | CPF_RepNotify, TEXT("OnRep_OwnerChar"));
	CBuilder.AddMemberVar(TEXT("OwnerGun"), PinObj(ClsGrappleGun), TEXT(""), CPF_Net | CPF_RepNotify, TEXT("OnRep_OwnerGun"));
	CBuilder.AddMemberVar(TEXT("BluePortal"), PinObj(BP_Portal->GeneratedClass), TEXT(""), CPF_Net);
	CBuilder.AddMemberVar(TEXT("OrangePortal"), PinObj(BP_Portal->GeneratedClass), TEXT(""), CPF_Net);
	CBuilder.AddMemberVar(TEXT("CoreMID"), PinObj(UMaterialInstanceDynamic::StaticClass()));
	CBuilder.AddMemberVar(TEXT("bGunEquipped"), PinBool(), TEXT("false"));
	CBuilder.AddMemberVar(TEXT("bVisualsSetup"), PinBool(), TEXT("false"));
	CBuilder.AddMemberVar(TEXT("LastFireTime"), PinFloat(), TEXT("-10.0"));
	CBuilder.AddMemberVar(TEXT("MaxFireRange"), PinFloat(), TEXT("10000.0"));
	CBuilder.AddMemberVar(TEXT("FireCooldown"), PinFloat(), TEXT("0.25"));
	CBuilder.AddMemberVar(TEXT("PortalExitOffset"), PinFloat(), TEXT("135.0"));
	CBuilder.AddMemberVar(TEXT("MomentumMultiplier"), PinFloat(), TEXT("1.15"));
	CBuilder.AddMemberVar(TEXT("MinExitSpeed"), PinFloat(), TEXT("650.0"));
	CBuilder.AddMemberVar(TEXT("MaxExitSpeed"), PinFloat(), TEXT("2800.0"));
	CBuilder.AddMemberVar(TEXT("TeleportCooldown"), PinFloat(), TEXT("0.60"));
	CBuilder.AddMemberVar(TEXT("FallImmunityDuration"), PinFloat(), TEXT("4.0"));
	CBuilder.AddMemberVar(TEXT("PortalScale"), PinFloat(), TEXT("1.75"));
	CBuilder.AddMemberVar(TEXT("EnableSceneCapture"), PinBool(), TEXT("true"));
	CBuilder.AddMemberVar(TEXT("FP_Offset"), PinVector(), TEXT("0.0,-2.0,7.0"));
	CBuilder.AddMemberVar(TEXT("FP_Rotation"), PinRotator(), TEXT("0.0,90.0,0.0"));
	CBuilder.AddMemberVar(TEXT("FP_Scale"), PinFloat(), TEXT("0.85"));

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP_Ctrl);
	FKismetEditorUtilities::CompileBlueprint(BP_Ctrl, EBlueprintCompileOptions::SkipGarbageCollection);

	// 函数 LoadConfigFromTable()：从 DT_PortalGunConfig["Default"] 读取全部 13 项配表参数
	{
		UK2Node_FunctionEntry* Entry = nullptr;
		UEdGraph* G = AddFunctionGraphWithEntry(BP_Ctrl, TEXT("LoadConfigFromTable"), Entry);
		FBPBuilder FB(BP_Ctrl, G);
		FB.SetPos(260, 0);
		auto* GetRow = FB.AddGetDataTableRow(PortalDT, TEXT("Default"));
		FB.LinkExec(Entry, GetRow);

		FB.StepX();
		auto* Brk = FB.AddBreakStruct(PortalStruct);
		FB.Connect(GetRow->GetResultPin(), FB.Pin(Brk, TEXT("ST_PortalGunConfig")));

		const TArray<FName> Fields = {
			TEXT("MaxFireRange"), TEXT("FireCooldown"), TEXT("PortalExitOffset"),
			TEXT("MomentumMultiplier"), TEXT("MinExitSpeed"), TEXT("MaxExitSpeed"),
			TEXT("TeleportCooldown"), TEXT("FallImmunityDuration"), TEXT("PortalScale"),
			TEXT("EnableSceneCapture"), TEXT("FP_Offset"), TEXT("FP_Rotation"), TEXT("FP_Scale"),
		};
		UEdGraphPin* LastExec = FB.Pin(GetRow, TEXT("Row Found"));
		for (FName Field : Fields)
		{
			FB.StepX(240);
			auto* SetV = FB.AddSetSelfVar(Field);
			FB.Connect(LastExec, FB.ExecIn(SetV));
			FB.Connect(FB.Pin(Brk, *Field.ToString()), FB.Pin(SetV, *Field.ToString()));
			LastExec = FB.ExecOut(SetV);
		}
		CBuilder.ErrorCount += FB.ErrorCount;
	}

	// 函数 HandleEquipped() / HandleUnequipped()
	// 关键修复：使用 SetRenderInMainPass(false)+SetCastShadow(false) 永久隐去原版钩爪模型，
	// 绝不与 DRG 的 FPMesh->SetVisibility 冲突，同时显式设置 FP/TP_PortalGunMesh 的 Visibility 与 HiddenInGame！
	auto BuildEquipToggleFunc = [&](FName FuncName, bool bEquip)
	{
		UK2Node_FunctionEntry* Entry = nullptr;
		UEdGraph* G = AddFunctionGraphWithEntry(BP_Ctrl, FuncName, Entry);
		FBPBuilder FB(BP_Ctrl, G);
		FB.SetPos(260, 0);

		auto* SetFlag = FB.AddSetSelfVar(TEXT("bGunEquipped"));
		FB.Pin(SetFlag, TEXT("bGunEquipped"))->DefaultValue = bEquip ? TEXT("true") : TEXT("false");
		FB.LinkExec(Entry, SetFlag);

		// 永久关闭原版钩爪 FPMesh / TPMesh 主通道渲染与阴影（保持骨骼动画与子组件挂载链路完好！）
		FB.StepX();
		auto* GetGun = FB.AddGetSelfVar(TEXT("OwnerGun"));
		auto* GetFPVanilla = FB.AddGetExtVar(ClsGrappleGun, TEXT("FPMesh"));
		FB.Connect(FB.Pin(GetGun, TEXT("OwnerGun")), FB.Pin(GetFPVanilla, TEXT("self")));
		auto* HideFPPass = FB.AddCall(UPrimitiveComponent::StaticClass(), TEXT("SetRenderInMainPass"));
		FB.LinkExec(SetFlag, HideFPPass);
		FB.Connect(FB.Pin(GetFPVanilla, TEXT("FPMesh")), FB.Pin(HideFPPass, TEXT("self")));
		FB.Pin(HideFPPass, TEXT("bValue"))->DefaultValue = TEXT("false");

		FB.StepX();
		auto* HideFPShadow = FB.AddCall(UPrimitiveComponent::StaticClass(), TEXT("SetCastShadow"));
		FB.LinkExec(HideFPPass, HideFPShadow);
		FB.Connect(FB.Pin(GetFPVanilla, TEXT("FPMesh")), FB.Pin(HideFPShadow, TEXT("self")));
		FB.Pin(HideFPShadow, TEXT("NewCastShadow"))->DefaultValue = TEXT("false");

		FB.StepX();
		auto* GetTPVanilla = FB.AddGetExtVar(ClsGrappleGun, TEXT("TPMesh"));
		FB.Connect(FB.Pin(GetGun, TEXT("OwnerGun")), FB.Pin(GetTPVanilla, TEXT("self")));
		auto* HideTPPass = FB.AddCall(UPrimitiveComponent::StaticClass(), TEXT("SetRenderInMainPass"));
		FB.LinkExec(HideFPShadow, HideTPPass);
		FB.Connect(FB.Pin(GetTPVanilla, TEXT("TPMesh")), FB.Pin(HideTPPass, TEXT("self")));
		FB.Pin(HideTPPass, TEXT("bValue"))->DefaultValue = TEXT("false");

		// 显式控制 FP_PortalGunMesh 与 TP_PortalGunMesh 的 Visibility + HiddenInGame
		FB.StepX();
		auto* GetFPMeshSelf = FB.AddGetSelfVar(TEXT("FP_PortalGunMesh"));
		auto* SetFPVis = FB.AddCall(USceneComponent::StaticClass(), TEXT("SetVisibility"));
		FB.LinkExec(HideTPPass, SetFPVis);
		FB.Connect(FB.Pin(GetFPMeshSelf, TEXT("FP_PortalGunMesh")), FB.Pin(SetFPVis, TEXT("self")));
		FB.Pin(SetFPVis, TEXT("bNewVisibility"))->DefaultValue = bEquip ? TEXT("true") : TEXT("false");
		FB.Pin(SetFPVis, TEXT("bPropagateToChildren"))->DefaultValue = TEXT("true");

		FB.StepX();
		auto* SetFPHid = FB.AddCall(USceneComponent::StaticClass(), TEXT("SetHiddenInGame"));
		FB.LinkExec(SetFPVis, SetFPHid);
		FB.Connect(FB.Pin(GetFPMeshSelf, TEXT("FP_PortalGunMesh")), FB.Pin(SetFPHid, TEXT("self")));
		FB.Pin(SetFPHid, TEXT("NewHidden"))->DefaultValue = bEquip ? TEXT("false") : TEXT("true");
		FB.Pin(SetFPHid, TEXT("bPropagateToChildren"))->DefaultValue = TEXT("true");

		FB.StepX();
		auto* GetTPMeshSelf = FB.AddGetSelfVar(TEXT("TP_PortalGunMesh"));
		auto* SetTPVis = FB.AddCall(USceneComponent::StaticClass(), TEXT("SetVisibility"));
		FB.LinkExec(SetFPHid, SetTPVis);
		FB.Connect(FB.Pin(GetTPMeshSelf, TEXT("TP_PortalGunMesh")), FB.Pin(SetTPVis, TEXT("self")));
		FB.Pin(SetTPVis, TEXT("bNewVisibility"))->DefaultValue = bEquip ? TEXT("true") : TEXT("false");
		FB.Pin(SetTPVis, TEXT("bPropagateToChildren"))->DefaultValue = TEXT("true");

		FB.StepX();
		auto* SetTPHid = FB.AddCall(USceneComponent::StaticClass(), TEXT("SetHiddenInGame"));
		FB.LinkExec(SetTPVis, SetTPHid);
		FB.Connect(FB.Pin(GetTPMeshSelf, TEXT("TP_PortalGunMesh")), FB.Pin(SetTPHid, TEXT("self")));
		FB.Pin(SetTPHid, TEXT("NewHidden"))->DefaultValue = bEquip ? TEXT("false") : TEXT("true");
		FB.Pin(SetTPHid, TEXT("bPropagateToChildren"))->DefaultValue = TEXT("true");

		// 仅对本地控制玩家开关 Input
		FB.StepX();
		auto* GetChar = FB.AddGetSelfVar(TEXT("OwnerChar"));
		auto* IsLocal = FB.AddCall(APawn::StaticClass(), TEXT("IsLocallyControlled"));
		FB.Connect(FB.Pin(GetChar, TEXT("OwnerChar")), FB.Pin(IsLocal, TEXT("self")));
		auto* BrLocal = FB.AddBranch();
		FB.LinkExec(SetTPHid, BrLocal);
		FB.Connect(FB.Pin(IsLocal, TEXT("ReturnValue")), FB.Pin(BrLocal, TEXT("Condition")));

		FB.StepX();
		auto* GetCtrl = FB.AddCall(APawn::StaticClass(), TEXT("GetController"));
		FB.Connect(FB.Pin(GetChar, TEXT("OwnerChar")), FB.Pin(GetCtrl, TEXT("self")));
		auto* CastPC = FB.AddCast(APlayerController::StaticClass());
		FB.Connect(FB.Pin(BrLocal, TEXT("then")), FB.ExecIn(CastPC));
		FB.Connect(FB.Pin(GetCtrl, TEXT("ReturnValue")), CastPC->GetCastSourcePin());

		FB.StepX();
		auto* ToggleIn = FB.AddCall(AActor::StaticClass(), bEquip ? TEXT("EnableInput") : TEXT("DisableInput"));
		FB.Connect(CastPC->GetValidCastPin(), FB.ExecIn(ToggleIn));
		FB.Connect(CastPC->GetCastResultPin(), FB.Pin(ToggleIn, TEXT("PlayerController")));

		CBuilder.ErrorCount += FB.ErrorCount;
	};
	BuildEquipToggleFunc(TEXT("HandleEquipped"), true);
	BuildEquipToggleFunc(TEXT("HandleUnequipped"), false);

	// BP_PortalGunController EventGraph
	{
		auto* EvInit = CBuilder.AddCustomEvent(TEXT("InitPortalGun"));
		CBuilder.SetPos(0, 460);
		auto* EvMulti = CBuilder.AddCustomEvent(
			TEXT("Multicast_OnPortalFired"),
			FUNC_Net | FUNC_NetMulticast,
			{
				{TEXT("bIsOrange"), PinBool()},
				{TEXT("PortalLoc"), PinVector()},
				{TEXT("PortalRot"), PinRotator()},
			});
		CBuilder.SetPos(0, 820);
		auto* EvSrvFire = CBuilder.AddCustomEvent(
			TEXT("Server_FirePortal"),
			FUNC_Net | FUNC_NetServer | FUNC_NetReliable,
			{
				{TEXT("bIsOrange"), PinBool()},
				{TEXT("CamLoc"), PinVector()},
				{TEXT("CamForward"), PinVector()},
			});
		CBuilder.SetPos(2600, 820);
		auto* EvLinkAndNotify = CBuilder.AddCustomEvent(
			TEXT("Internal_LinkAndNotify"),
			0,
			{
				{TEXT("bIsOrange"), PinBool()},
				{TEXT("PortalLoc"), PinVector()},
				{TEXT("PortalRot"), PinRotator()},
			});
		CBuilder.SetPos(0, 1520);
		auto* EvClear = CBuilder.AddCustomEvent(TEXT("Server_ClearPortals"), FUNC_Net | FUNC_NetServer | FUNC_NetReliable);
		auto* EvClearOrange = CBuilder.AddCustomEvent(TEXT("Internal_ClearOrange"));

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP_Ctrl);
		FKismetEditorUtilities::CompileBlueprint(BP_Ctrl, EBlueprintCompileOptions::SkipGarbageCollection);

		// 1. CustomEvent: InitPortalGun
		CBuilder.SetPos(0, 0);
		CBuilder.StepX();
		auto* ValidChar = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OwnerChar")), TEXT("OwnerChar")), CBuilder.Pin(ValidChar, TEXT("Object")));
		auto* ValidGun = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OwnerGun")), TEXT("OwnerGun")), CBuilder.Pin(ValidGun, TEXT("Object")));
		auto* NotSetup = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("bVisualsSetup")), TEXT("bVisualsSetup")), CBuilder.Pin(NotSetup, TEXT("A")));
		auto* And1 = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
		CBuilder.Connect(CBuilder.Pin(ValidChar, TEXT("ReturnValue")), CBuilder.Pin(And1, TEXT("A")));
		CBuilder.Connect(CBuilder.Pin(ValidGun, TEXT("ReturnValue")), CBuilder.Pin(And1, TEXT("B")));
		auto* And2 = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
		CBuilder.Connect(CBuilder.Pin(And1, TEXT("ReturnValue")), CBuilder.Pin(And2, TEXT("A")));
		CBuilder.Connect(CBuilder.Pin(NotSetup, TEXT("ReturnValue")), CBuilder.Pin(And2, TEXT("B")));
		auto* BrReady = CBuilder.AddBranch();
		CBuilder.LinkExec(EvInit, BrReady);
		CBuilder.Connect(CBuilder.Pin(And2, TEXT("ReturnValue")), CBuilder.Pin(BrReady, TEXT("Condition")));

		CBuilder.StepX();
		auto* SetSetup = CBuilder.AddSetSelfVar(TEXT("bVisualsSetup"));
		CBuilder.Pin(SetSetup, TEXT("bVisualsSetup"))->DefaultValue = TEXT("true");
		CBuilder.Connect(CBuilder.Pin(BrReady, TEXT("then")), CBuilder.ExecIn(SetSetup));

		CBuilder.StepX();
		auto* CallLoadCfg = CBuilder.AddSelfCall(TEXT("LoadConfigFromTable"));
		CBuilder.LinkExec(SetSetup, CallLoadCfg);

		// 禁用原版钩爪发射：CanBeUsed = false, MaxDistance = 0
		CBuilder.StepX();
		auto* GetGun = CBuilder.AddGetSelfVar(TEXT("OwnerGun"));
		auto* SetCanUse = CBuilder.AddSetExtVar(ClsGrappleGun, TEXT("CanBeUsed"));
		CBuilder.LinkExec(CallLoadCfg, SetCanUse);
		CBuilder.Connect(CBuilder.Pin(GetGun, TEXT("OwnerGun")), CBuilder.Pin(SetCanUse, TEXT("self")));
		CBuilder.Pin(SetCanUse, TEXT("CanBeUsed"))->DefaultValue = TEXT("false");

		CBuilder.StepX();
		auto* SetMaxDist = CBuilder.AddSetExtVar(ClsGrappleGun, TEXT("MaxDistance"));
		CBuilder.LinkExec(SetCanUse, SetMaxDist);
		CBuilder.Connect(CBuilder.Pin(GetGun, TEXT("OwnerGun")), CBuilder.Pin(SetMaxDist, TEXT("self")));
		CBuilder.Pin(SetMaxDist, TEXT("MaxDistance"))->DefaultValue = TEXT("0.0");

		// 永久屏蔽原版钩爪 FPMesh / TPMesh 的主通道渲染（绝不触碰 FPMesh.SetVisibility！）
		CBuilder.StepX();
		auto* GetFPMesh = CBuilder.AddGetExtVar(ClsGrappleGun, TEXT("FPMesh"));
		CBuilder.Connect(CBuilder.Pin(GetGun, TEXT("OwnerGun")), CBuilder.Pin(GetFPMesh, TEXT("self")));
		auto* HideFPPass = CBuilder.AddCall(UPrimitiveComponent::StaticClass(), TEXT("SetRenderInMainPass"));
		CBuilder.LinkExec(SetMaxDist, HideFPPass);
		CBuilder.Connect(CBuilder.Pin(GetFPMesh, TEXT("FPMesh")), CBuilder.Pin(HideFPPass, TEXT("self")));
		CBuilder.Pin(HideFPPass, TEXT("bValue"))->DefaultValue = TEXT("false");

		CBuilder.StepX();
		auto* HideFPShad = CBuilder.AddCall(UPrimitiveComponent::StaticClass(), TEXT("SetCastShadow"));
		CBuilder.LinkExec(HideFPPass, HideFPShad);
		CBuilder.Connect(CBuilder.Pin(GetFPMesh, TEXT("FPMesh")), CBuilder.Pin(HideFPShad, TEXT("self")));
		CBuilder.Pin(HideFPShad, TEXT("NewCastShadow"))->DefaultValue = TEXT("false");

		CBuilder.StepX();
		auto* GetTPMesh = CBuilder.AddGetExtVar(ClsGrappleGun, TEXT("TPMesh"));
		CBuilder.Connect(CBuilder.Pin(GetGun, TEXT("OwnerGun")), CBuilder.Pin(GetTPMesh, TEXT("self")));
		auto* HideTPPass = CBuilder.AddCall(UPrimitiveComponent::StaticClass(), TEXT("SetRenderInMainPass"));
		CBuilder.LinkExec(HideFPShad, HideTPPass);
		CBuilder.Connect(CBuilder.Pin(GetTPMesh, TEXT("TPMesh")), CBuilder.Pin(HideTPPass, TEXT("self")));
		CBuilder.Pin(HideTPPass, TEXT("bValue"))->DefaultValue = TEXT("false");

		CBuilder.StepX();
		auto* HideTPShad = CBuilder.AddCall(UPrimitiveComponent::StaticClass(), TEXT("SetCastShadow"));
		CBuilder.LinkExec(HideTPPass, HideTPShad);
		CBuilder.Connect(CBuilder.Pin(GetTPMesh, TEXT("TPMesh")), CBuilder.Pin(HideTPShad, TEXT("self")));
		CBuilder.Pin(HideTPShad, TEXT("NewCastShadow"))->DefaultValue = TEXT("false");

		// Attach FP_PortalGunMesh -> OwnerGun->FPMesh 并应用配表偏移/Yaw+90°旋转/缩放
		CBuilder.StepX();
		auto* GetFPPortal = CBuilder.AddGetSelfVar(TEXT("FP_PortalGunMesh"));
		auto* AttachFP = CBuilder.AddCall(USceneComponent::StaticClass(), TEXT("K2_AttachToComponent"));
		CBuilder.LinkExec(HideTPShad, AttachFP);
		CBuilder.Connect(CBuilder.Pin(GetFPPortal, TEXT("FP_PortalGunMesh")), CBuilder.Pin(AttachFP, TEXT("self")));
		CBuilder.Connect(CBuilder.Pin(GetFPMesh, TEXT("FPMesh")), CBuilder.Pin(AttachFP, TEXT("Parent")));
		CBuilder.Pin(AttachFP, TEXT("LocationRule"))->DefaultValue = TEXT("KeepRelative");
		CBuilder.Pin(AttachFP, TEXT("RotationRule"))->DefaultValue = TEXT("KeepRelative");
		CBuilder.Pin(AttachFP, TEXT("ScaleRule"))->DefaultValue = TEXT("KeepRelative");

		CBuilder.StepX();
		auto* SetFPRel = CBuilder.AddCall(USceneComponent::StaticClass(), TEXT("K2_SetRelativeLocationAndRotation"));
		CBuilder.LinkExec(AttachFP, SetFPRel);
		CBuilder.Connect(CBuilder.Pin(GetFPPortal, TEXT("FP_PortalGunMesh")), CBuilder.Pin(SetFPRel, TEXT("self")));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("FP_Offset")), TEXT("FP_Offset")), CBuilder.Pin(SetFPRel, TEXT("NewLocation")));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("FP_Rotation")), TEXT("FP_Rotation")), CBuilder.Pin(SetFPRel, TEXT("NewRotation")));

		CBuilder.StepX();
		auto* GetScaleF = CBuilder.AddGetSelfVar(TEXT("FP_Scale"));
		auto* MakeScaleV = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeVector"));
		CBuilder.Connect(CBuilder.Pin(GetScaleF, TEXT("FP_Scale")), CBuilder.Pin(MakeScaleV, TEXT("X")));
		CBuilder.Connect(CBuilder.Pin(GetScaleF, TEXT("FP_Scale")), CBuilder.Pin(MakeScaleV, TEXT("Y")));
		CBuilder.Connect(CBuilder.Pin(GetScaleF, TEXT("FP_Scale")), CBuilder.Pin(MakeScaleV, TEXT("Z")));
		auto* SetFPScale = CBuilder.AddCall(USceneComponent::StaticClass(), TEXT("SetRelativeScale3D"));
		CBuilder.LinkExec(SetFPRel, SetFPScale);
		CBuilder.Connect(CBuilder.Pin(GetFPPortal, TEXT("FP_PortalGunMesh")), CBuilder.Pin(SetFPScale, TEXT("self")));
		CBuilder.Connect(CBuilder.Pin(MakeScaleV, TEXT("ReturnValue")), CBuilder.Pin(SetFPScale, TEXT("NewScale3D")));

		// 创建动态核心材质实例 CoreMID
		CBuilder.StepX();
		auto* MakeCoreMID = CBuilder.AddCall(UPrimitiveComponent::StaticClass(), TEXT("CreateDynamicMaterialInstance"));
		CBuilder.LinkExec(SetFPScale, MakeCoreMID);
		CBuilder.Connect(CBuilder.Pin(GetFPPortal, TEXT("FP_PortalGunMesh")), CBuilder.Pin(MakeCoreMID, TEXT("self")));
		CBuilder.Pin(MakeCoreMID, TEXT("ElementIndex"))->DefaultValue = FString::FromInt(CoreSlotIdx);
		CBuilder.Pin(MakeCoreMID, TEXT("SourceMaterial"))->DefaultObject = MatCore;
		auto* SetCoreMID = CBuilder.AddSetSelfVar(TEXT("CoreMID"));
		CBuilder.LinkExec(MakeCoreMID, SetCoreMID);
		CBuilder.Connect(CBuilder.Pin(MakeCoreMID, TEXT("ReturnValue")), CBuilder.Pin(SetCoreMID, TEXT("CoreMID")));

		// Attach TP_PortalGunMesh -> OwnerGun->TPMesh 并同步应用相同朝向/偏移/缩放（修正第三人称横置）
		CBuilder.StepX();
		auto* GetTPPortal = CBuilder.AddGetSelfVar(TEXT("TP_PortalGunMesh"));
		auto* AttachTP = CBuilder.AddCall(USceneComponent::StaticClass(), TEXT("K2_AttachToComponent"));
		CBuilder.LinkExec(SetCoreMID, AttachTP);
		CBuilder.Connect(CBuilder.Pin(GetTPPortal, TEXT("TP_PortalGunMesh")), CBuilder.Pin(AttachTP, TEXT("self")));
		CBuilder.Connect(CBuilder.Pin(GetTPMesh, TEXT("TPMesh")), CBuilder.Pin(AttachTP, TEXT("Parent")));
		CBuilder.Pin(AttachTP, TEXT("LocationRule"))->DefaultValue = TEXT("KeepRelative");
		CBuilder.Pin(AttachTP, TEXT("RotationRule"))->DefaultValue = TEXT("KeepRelative");
		CBuilder.Pin(AttachTP, TEXT("ScaleRule"))->DefaultValue = TEXT("KeepRelative");

		CBuilder.StepX();
		auto* SetTPRel = CBuilder.AddCall(USceneComponent::StaticClass(), TEXT("K2_SetRelativeLocationAndRotation"));
		CBuilder.LinkExec(AttachTP, SetTPRel);
		CBuilder.Connect(CBuilder.Pin(GetTPPortal, TEXT("TP_PortalGunMesh")), CBuilder.Pin(SetTPRel, TEXT("self")));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("FP_Offset")), TEXT("FP_Offset")), CBuilder.Pin(SetTPRel, TEXT("NewLocation")));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("FP_Rotation")), TEXT("FP_Rotation")), CBuilder.Pin(SetTPRel, TEXT("NewRotation")));

		CBuilder.StepX();
		auto* SetTPScale = CBuilder.AddCall(USceneComponent::StaticClass(), TEXT("SetRelativeScale3D"));
		CBuilder.LinkExec(SetTPRel, SetTPScale);
		CBuilder.Connect(CBuilder.Pin(GetTPPortal, TEXT("TP_PortalGunMesh")), CBuilder.Pin(SetTPScale, TEXT("self")));
		CBuilder.Connect(CBuilder.Pin(MakeScaleV, TEXT("ReturnValue")), CBuilder.Pin(SetTPScale, TEXT("NewScale3D")));

		// 绑定 OwnerGun->OnEqipped & OnUnEquipped（保留零延迟委托响应）
		CBuilder.StepX();
		FMulticastDelegateProperty* EqProp = nullptr;
		auto* BindEq = CBuilder.AddDelegateBind(ClsGrappleGun, TEXT("OnEqipped"), EqProp);
		CBuilder.LinkExec(SetTPScale, BindEq);
		CBuilder.Connect(CBuilder.Pin(GetGun, TEXT("OwnerGun")), CBuilder.Pin(BindEq, TEXT("self")));
		if (auto* EvEq = CBuilder.AddCustomEventFromDelegate(TEXT("OnGunEquippedEvent"), EqProp))
		{
			CBuilder.Connect(CBuilder.Pin(EvEq, TEXT("OutputDelegate")), BindEq->GetDelegatePin());
			CBuilder.LinkExec(EvEq, CBuilder.AddSelfCall(TEXT("HandleEquipped")));
		}

		CBuilder.StepX();
		FMulticastDelegateProperty* UnEqProp = nullptr;
		auto* BindUnEq = CBuilder.AddDelegateBind(ClsGrappleGun, TEXT("OnUnEquipped"), UnEqProp);
		CBuilder.LinkExec(BindEq, BindUnEq);
		CBuilder.Connect(CBuilder.Pin(GetGun, TEXT("OwnerGun")), CBuilder.Pin(BindUnEq, TEXT("self")));
		if (auto* EvUnEq = CBuilder.AddCustomEventFromDelegate(TEXT("OnGunUnequippedEvent"), UnEqProp))
		{
			CBuilder.Connect(CBuilder.Pin(EvUnEq, TEXT("OutputDelegate")), BindUnEq->GetDelegatePin());
			CBuilder.LinkExec(EvUnEq, CBuilder.AddSelfCall(TEXT("HandleUnequipped")));
		}

		// 初始化立即按实际持枪状态同步一次
		CBuilder.StepX();
		auto* GetInvInit = CBuilder.AddGetExtVar(ClsPlayerChar, TEXT("InventoryComponent"));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OwnerChar")), TEXT("OwnerChar")), CBuilder.Pin(GetInvInit, TEXT("self")));
		auto* GetEqItemInit = CBuilder.AddCall(ClsInventory, TEXT("GetEquippedItem"));
		CBuilder.Connect(CBuilder.Pin(GetInvInit, TEXT("InventoryComponent")), CBuilder.Pin(GetEqItemInit, TEXT("self")));
		auto* EqInitNow = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ObjectObject"));
		CBuilder.Connect(CBuilder.Pin(GetEqItemInit, TEXT("ReturnValue")), CBuilder.Pin(EqInitNow, TEXT("A")));
		CBuilder.Connect(CBuilder.Pin(GetGun, TEXT("OwnerGun")), CBuilder.Pin(EqInitNow, TEXT("B")));
		auto* BrEq = CBuilder.AddBranch();
		CBuilder.LinkExec(BindUnEq, BrEq);
		CBuilder.Connect(CBuilder.Pin(EqInitNow, TEXT("ReturnValue")), CBuilder.Pin(BrEq, TEXT("Condition")));
		CBuilder.StepX();
		CBuilder.Connect(CBuilder.Pin(BrEq, TEXT("then")), CBuilder.ExecIn(CBuilder.AddSelfCall(TEXT("HandleEquipped"))));
		CBuilder.Connect(CBuilder.Pin(BrEq, TEXT("else")), CBuilder.ExecIn(CBuilder.AddSelfCall(TEXT("HandleUnequipped"))));

		// 2. BeginPlay -> InitPortalGun
		CBuilder.SetPos(0, -260);
		auto* EvBegin = CBuilder.AddEvent(AActor::StaticClass(), TEXT("ReceiveBeginPlay"));
		CBuilder.StepX();
		CBuilder.LinkExec(EvBegin, CBuilder.AddSelfCall(TEXT("InitPortalGun")));

		// 3. ReceiveTick -> 100% 防丢失切枪状态守护（O(1) 指针比对 + DRG 强行隐藏后自动自愈！）
		CBuilder.SetPos(0, -680);
		auto* EvCtrlTick = CBuilder.AddEvent(AActor::StaticClass(), TEXT("ReceiveTick"));
		CBuilder.StepX();
		auto* BrSetupTick = CBuilder.AddBranch();
		CBuilder.LinkExec(EvCtrlTick, BrSetupTick);
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("bVisualsSetup")), TEXT("bVisualsSetup")), CBuilder.Pin(BrSetupTick, TEXT("Condition")));

		CBuilder.StepX();
		auto* GetCharTick = CBuilder.AddGetSelfVar(TEXT("OwnerChar"));
		auto* GetGunTick = CBuilder.AddGetSelfVar(TEXT("OwnerGun"));
		auto* VCharTick = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		CBuilder.Connect(CBuilder.Pin(GetCharTick, TEXT("OwnerChar")), CBuilder.Pin(VCharTick, TEXT("Object")));
		auto* VGunTick = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		CBuilder.Connect(CBuilder.Pin(GetGunTick, TEXT("OwnerGun")), CBuilder.Pin(VGunTick, TEXT("Object")));
		auto* AndTickV = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
		CBuilder.Connect(CBuilder.Pin(VCharTick, TEXT("ReturnValue")), CBuilder.Pin(AndTickV, TEXT("A")));
		CBuilder.Connect(CBuilder.Pin(VGunTick, TEXT("ReturnValue")), CBuilder.Pin(AndTickV, TEXT("B")));
		auto* BrValidTick = CBuilder.AddBranch();
		CBuilder.Connect(CBuilder.Pin(BrSetupTick, TEXT("then")), CBuilder.ExecIn(BrValidTick));
		CBuilder.Connect(CBuilder.Pin(AndTickV, TEXT("ReturnValue")), CBuilder.Pin(BrValidTick, TEXT("Condition")));

		CBuilder.StepX();
		auto* GetInvTick = CBuilder.AddGetExtVar(ClsPlayerChar, TEXT("InventoryComponent"));
		CBuilder.Connect(CBuilder.Pin(GetCharTick, TEXT("OwnerChar")), CBuilder.Pin(GetInvTick, TEXT("self")));
		auto* GetEqTick = CBuilder.AddCall(ClsInventory, TEXT("GetEquippedItem"));
		CBuilder.Connect(CBuilder.Pin(GetInvTick, TEXT("InventoryComponent")), CBuilder.Pin(GetEqTick, TEXT("self")));
		auto* NowEqTick = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ObjectObject"));
		CBuilder.Connect(CBuilder.Pin(GetEqTick, TEXT("ReturnValue")), CBuilder.Pin(NowEqTick, TEXT("A")));
		CBuilder.Connect(CBuilder.Pin(GetGunTick, TEXT("OwnerGun")), CBuilder.Pin(NowEqTick, TEXT("B")));

		auto* GetPrevEq = CBuilder.AddGetSelfVar(TEXT("bGunEquipped"));
		auto* StateChanged = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("NotEqual_BoolBool"));
		CBuilder.Connect(CBuilder.Pin(NowEqTick, TEXT("ReturnValue")), CBuilder.Pin(StateChanged, TEXT("A")));
		CBuilder.Connect(CBuilder.Pin(GetPrevEq, TEXT("bGunEquipped")), CBuilder.Pin(StateChanged, TEXT("B")));

		auto* BrChanged = CBuilder.AddBranch();
		CBuilder.Connect(CBuilder.Pin(BrValidTick, TEXT("then")), CBuilder.ExecIn(BrChanged));
		CBuilder.Connect(CBuilder.Pin(StateChanged, TEXT("ReturnValue")), CBuilder.Pin(BrChanged, TEXT("Condition")));

		// 状态发生变化（切入或切出槽位 3）
		CBuilder.StepX();
		auto* BrToEq = CBuilder.AddBranch();
		CBuilder.Connect(CBuilder.Pin(BrChanged, TEXT("then")), CBuilder.ExecIn(BrToEq));
		CBuilder.Connect(CBuilder.Pin(NowEqTick, TEXT("ReturnValue")), CBuilder.Pin(BrToEq, TEXT("Condition")));
		CBuilder.Connect(CBuilder.Pin(BrToEq, TEXT("then")), CBuilder.ExecIn(CBuilder.AddSelfCall(TEXT("HandleEquipped"))));
		CBuilder.Connect(CBuilder.Pin(BrToEq, TEXT("else")), CBuilder.ExecIn(CBuilder.AddSelfCall(TEXT("HandleUnequipped"))));

		// 状态未变但正在持枪：若 DRG 切枪动画/更新逻辑把我们的 FP_PortalGunMesh 误藏了，立刻自愈显示！
		auto* BrHold = CBuilder.AddBranch();
		CBuilder.Connect(CBuilder.Pin(BrChanged, TEXT("else")), CBuilder.ExecIn(BrHold));
		CBuilder.Connect(CBuilder.Pin(GetPrevEq, TEXT("bGunEquipped")), CBuilder.Pin(BrHold, TEXT("Condition")));

		auto* GetFPHold = CBuilder.AddGetSelfVar(TEXT("FP_PortalGunMesh"));
		auto* IsFPVis = CBuilder.AddCall(USceneComponent::StaticClass(), TEXT("IsVisible"));
		CBuilder.Connect(CBuilder.Pin(GetFPHold, TEXT("FP_PortalGunMesh")), CBuilder.Pin(IsFPVis, TEXT("self")));
		auto* GetFPHid = CBuilder.AddGetExtVar(USceneComponent::StaticClass(), TEXT("bHiddenInGame"));
		CBuilder.Connect(CBuilder.Pin(GetFPHold, TEXT("FP_PortalGunMesh")), CBuilder.Pin(GetFPHid, TEXT("self")));
		auto* NotFPHid = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"));
		CBuilder.Connect(CBuilder.Pin(GetFPHid, TEXT("bHiddenInGame")), CBuilder.Pin(NotFPHid, TEXT("A")));
		auto* FPShownOk = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
		CBuilder.Connect(CBuilder.Pin(IsFPVis, TEXT("ReturnValue")), CBuilder.Pin(FPShownOk, TEXT("A")));
		CBuilder.Connect(CBuilder.Pin(NotFPHid, TEXT("ReturnValue")), CBuilder.Pin(FPShownOk, TEXT("B")));
		auto* BrVisOk = CBuilder.AddBranch();
		CBuilder.Connect(CBuilder.Pin(BrHold, TEXT("then")), CBuilder.ExecIn(BrVisOk));
		CBuilder.Connect(CBuilder.Pin(FPShownOk, TEXT("ReturnValue")), CBuilder.Pin(BrVisOk, TEXT("Condition")));
		// 若被 DRG 意外隐藏（else），立刻调用 HandleEquipped 恢复可见
		CBuilder.Connect(CBuilder.Pin(BrVisOk, TEXT("else")), CBuilder.ExecIn(CBuilder.AddSelfCall(TEXT("HandleEquipped"))));

		// 4. Multicast_OnPortalFired(bIsOrange, PortalLoc, PortalRot) -> 核心变色 + 射击音效 + 开门音效 + 开门粒子
		CBuilder.SetPos(320, 460);
		auto* FirePitch = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
		CBuilder.Pin(FirePitch, TEXT("A"))->DefaultValue = TEXT("1.16");
		CBuilder.Pin(FirePitch, TEXT("B"))->DefaultValue = TEXT("0.92");
		CBuilder.Connect(CBuilder.Pin(EvMulti, TEXT("bIsOrange")), CBuilder.Pin(FirePitch, TEXT("bPickA")));

		auto* CharLocFire = CBuilder.AddCall(AActor::StaticClass(), TEXT("K2_GetActorLocation"));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OwnerChar")), TEXT("OwnerChar")), CBuilder.Pin(CharLocFire, TEXT("self")));

		auto* PlayShotSfx = CBuilder.AddCall(UGameplayStatics::StaticClass(), TEXT("PlaySoundAtLocation"));
		CBuilder.LinkExec(EvMulti, PlayShotSfx);
		CBuilder.Pin(PlayShotSfx, TEXT("Sound"))->DefaultObject = SfxFire;
		CBuilder.Connect(CBuilder.Pin(CharLocFire, TEXT("ReturnValue")), CBuilder.Pin(PlayShotSfx, TEXT("Location")));
		CBuilder.Pin(PlayShotSfx, TEXT("VolumeMultiplier"))->DefaultValue = TEXT("0.75");
		CBuilder.Connect(CBuilder.Pin(FirePitch, TEXT("ReturnValue")), CBuilder.Pin(PlayShotSfx, TEXT("PitchMultiplier")));

		CBuilder.StepX();
		auto* PlayOpenSfx = CBuilder.AddCall(UGameplayStatics::StaticClass(), TEXT("PlaySoundAtLocation"));
		CBuilder.LinkExec(PlayShotSfx, PlayOpenSfx);
		CBuilder.Pin(PlayOpenSfx, TEXT("Sound"))->DefaultObject = SfxPortalOpen;
		CBuilder.Connect(CBuilder.Pin(EvMulti, TEXT("PortalLoc")), CBuilder.Pin(PlayOpenSfx, TEXT("Location")));
		CBuilder.Pin(PlayOpenSfx, TEXT("VolumeMultiplier"))->DefaultValue = TEXT("0.9");
		CBuilder.Connect(CBuilder.Pin(FirePitch, TEXT("ReturnValue")), CBuilder.Pin(PlayOpenSfx, TEXT("PitchMultiplier")));

		CBuilder.StepX();
		auto* SpawnOpenVfx = CBuilder.AddCall(UGameplayStatics::StaticClass(), TEXT("SpawnEmitterAtLocation"));
		CBuilder.LinkExec(PlayOpenSfx, SpawnOpenVfx);
		CBuilder.Pin(SpawnOpenVfx, TEXT("EmitterTemplate"))->DefaultObject = VfxPortalOpen;
		CBuilder.Connect(CBuilder.Pin(EvMulti, TEXT("PortalLoc")), CBuilder.Pin(SpawnOpenVfx, TEXT("Location")));
		CBuilder.Connect(CBuilder.Pin(EvMulti, TEXT("PortalRot")), CBuilder.Pin(SpawnOpenVfx, TEXT("Rotation")));
		CBuilder.Pin(SpawnOpenVfx, TEXT("Scale"))->DefaultValue = TEXT("1.35,1.35,1.35");
		CBuilder.Pin(SpawnOpenVfx, TEXT("bAutoDestroy"))->DefaultValue = TEXT("true");

		CBuilder.StepX();
		auto* ValidMID = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("CoreMID")), TEXT("CoreMID")), CBuilder.Pin(ValidMID, TEXT("Object")));
		auto* BrMID = CBuilder.AddBranch();
		CBuilder.LinkExec(SpawnOpenVfx, BrMID);
		CBuilder.Connect(CBuilder.Pin(ValidMID, TEXT("ReturnValue")), CBuilder.Pin(BrMID, TEXT("Condition")));

		CBuilder.StepX();
		auto* BrColor = CBuilder.AddBranch();
		CBuilder.Connect(CBuilder.Pin(BrMID, TEXT("then")), CBuilder.ExecIn(BrColor));
		CBuilder.Connect(CBuilder.Pin(EvMulti, TEXT("bIsOrange")), CBuilder.Pin(BrColor, TEXT("Condition")));

		CBuilder.StepX();
		auto* SetCoreO = CBuilder.AddCall(UMaterialInstanceDynamic::StaticClass(), TEXT("SetVectorParameterValue"));
		CBuilder.Connect(CBuilder.Pin(BrColor, TEXT("then")), CBuilder.ExecIn(SetCoreO));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("CoreMID")), TEXT("CoreMID")), CBuilder.Pin(SetCoreO, TEXT("self")));
		CBuilder.Pin(SetCoreO, TEXT("ParameterName"))->DefaultValue = TEXT("CoreColor");
		CBuilder.Pin(SetCoreO, TEXT("Value"))->DefaultValue = TEXT("(R=1.0,G=0.36,B=0.02,A=1.0)");

		auto* SetCoreB = CBuilder.AddCall(UMaterialInstanceDynamic::StaticClass(), TEXT("SetVectorParameterValue"));
		CBuilder.Connect(CBuilder.Pin(BrColor, TEXT("else")), CBuilder.ExecIn(SetCoreB));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("CoreMID")), TEXT("CoreMID")), CBuilder.Pin(SetCoreB, TEXT("self")));
		CBuilder.Pin(SetCoreB, TEXT("ParameterName"))->DefaultValue = TEXT("CoreColor");
		CBuilder.Pin(SetCoreB, TEXT("Value"))->DefaultValue = TEXT("(R=0.04,G=0.62,B=1.0,A=1.0)");

		// 5. Server_FirePortal(bIsOrange, CamLoc, CamForward)
		CBuilder.SetPos(320, 820);
		auto* MulRange = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Multiply_VectorFloat"));
		CBuilder.Connect(CBuilder.Pin(EvSrvFire, TEXT("CamForward")), CBuilder.Pin(MulRange, TEXT("A")));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("MaxFireRange")), TEXT("MaxFireRange")), CBuilder.Pin(MulRange, TEXT("B")));
		auto* AddEnd = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Add_VectorVector"));
		CBuilder.Connect(CBuilder.Pin(EvSrvFire, TEXT("CamLoc")), CBuilder.Pin(AddEnd, TEXT("A")));
		CBuilder.Connect(CBuilder.Pin(MulRange, TEXT("ReturnValue")), CBuilder.Pin(AddEnd, TEXT("B")));

		auto* IgnoreArr = CBuilder.AddMakeArray(4);
		auto* Trace = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("LineTraceSingle"));
		CBuilder.LinkExec(EvSrvFire, Trace);
		CBuilder.Connect(CBuilder.Pin(EvSrvFire, TEXT("CamLoc")), CBuilder.Pin(Trace, TEXT("Start")));
		CBuilder.Connect(CBuilder.Pin(AddEnd, TEXT("ReturnValue")), CBuilder.Pin(Trace, TEXT("End")));
		CBuilder.Pin(Trace, TEXT("TraceChannel"))->DefaultValue = TEXT("TraceTypeQuery1");
		CBuilder.Pin(Trace, TEXT("bTraceComplex"))->DefaultValue = TEXT("false");
		CBuilder.Connect(CBuilder.Pin(IgnoreArr, TEXT("Array")), CBuilder.Pin(Trace, TEXT("ActorsToIgnore")));
		IgnoreArr->NotifyPinConnectionListChanged(IgnoreArr->GetOutputPin());
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OwnerChar")), TEXT("OwnerChar")), CBuilder.Pin(IgnoreArr, TEXT("[0]")));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OwnerGun")), TEXT("OwnerGun")), CBuilder.Pin(IgnoreArr, TEXT("[1]")));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("BluePortal")), TEXT("BluePortal")), CBuilder.Pin(IgnoreArr, TEXT("[2]")));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OrangePortal")), TEXT("OrangePortal")), CBuilder.Pin(IgnoreArr, TEXT("[3]")));
		CBuilder.Pin(Trace, TEXT("DrawDebugType"))->DefaultValue = TEXT("None");
		CBuilder.Pin(Trace, TEXT("bIgnoreSelf"))->DefaultValue = TEXT("true");

		CBuilder.StepX();
		auto* BrHit = CBuilder.AddBranch();
		CBuilder.LinkExec(Trace, BrHit);
		CBuilder.Connect(CBuilder.Pin(Trace, TEXT("ReturnValue")), CBuilder.Pin(BrHit, TEXT("Condition")));

		CBuilder.StepX();
		auto* BrkHit = CBuilder.AddCall(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
		CBuilder.Connect(CBuilder.Pin(Trace, TEXT("OutHit")), CBuilder.Pin(BrkHit, TEXT("Hit")));

		// 拒绝命中 Pawn（防止门贴在虫子或队友身上）
		auto* CastPawn = CBuilder.AddCast(APawn::StaticClass());
		CBuilder.Connect(CBuilder.Pin(BrHit, TEXT("then")), CBuilder.ExecIn(CastPawn));
		CBuilder.Connect(CBuilder.Pin(BrkHit, TEXT("HitActor")), CastPawn->GetCastSourcePin());

		// 贴墙生成位姿：ImpactPoint + ImpactNormal * 3.0, MakeRotFromX(ImpactNormal)
		CBuilder.StepX();
		auto* NormOff = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Multiply_VectorFloat"));
		CBuilder.Connect(CBuilder.Pin(BrkHit, TEXT("ImpactNormal")), CBuilder.Pin(NormOff, TEXT("A")));
		CBuilder.Pin(NormOff, TEXT("B"))->DefaultValue = TEXT("3.0");
		auto* SpawnLoc = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Add_VectorVector"));
		CBuilder.Connect(CBuilder.Pin(BrkHit, TEXT("ImpactPoint")), CBuilder.Pin(SpawnLoc, TEXT("A")));
		CBuilder.Connect(CBuilder.Pin(NormOff, TEXT("ReturnValue")), CBuilder.Pin(SpawnLoc, TEXT("B")));
		auto* SpawnRot = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeRotFromX"));
		CBuilder.Connect(CBuilder.Pin(BrkHit, TEXT("ImpactNormal")), CBuilder.Pin(SpawnRot, TEXT("X")));
		auto* SpawnTf = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
		CBuilder.Connect(CBuilder.Pin(SpawnLoc, TEXT("ReturnValue")), CBuilder.Pin(SpawnTf, TEXT("Location")));
		CBuilder.Connect(CBuilder.Pin(SpawnRot, TEXT("ReturnValue")), CBuilder.Pin(SpawnTf, TEXT("Rotation")));

		// 公共收尾：配对两扇门、刷新两侧透视材质并广播音效特效
		CBuilder.SetPos(2920, 820);
		{
			CBuilder.StepX();
			auto* VBlue = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("BluePortal")), TEXT("BluePortal")), CBuilder.Pin(VBlue, TEXT("Object")));
			auto* VOrange = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OrangePortal")), TEXT("OrangePortal")), CBuilder.Pin(VOrange, TEXT("Object")));
			auto* BothValid = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
			CBuilder.Connect(CBuilder.Pin(VBlue, TEXT("ReturnValue")), CBuilder.Pin(BothValid, TEXT("A")));
			CBuilder.Connect(CBuilder.Pin(VOrange, TEXT("ReturnValue")), CBuilder.Pin(BothValid, TEXT("B")));
			auto* BrBoth = CBuilder.AddBranch();
			CBuilder.LinkExec(EvLinkAndNotify, BrBoth);
			CBuilder.Connect(CBuilder.Pin(BothValid, TEXT("ReturnValue")), CBuilder.Pin(BrBoth, TEXT("Condition")));

			CBuilder.StepX();
			auto* SetBLink = CBuilder.AddSetExtVar(BP_Portal->GeneratedClass, TEXT("LinkedPortal"));
			CBuilder.Connect(CBuilder.Pin(BrBoth, TEXT("then")), CBuilder.ExecIn(SetBLink));
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("BluePortal")), TEXT("BluePortal")), CBuilder.Pin(SetBLink, TEXT("self")));
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OrangePortal")), TEXT("OrangePortal")), CBuilder.Pin(SetBLink, TEXT("LinkedPortal")));

			CBuilder.StepX();
			auto* SetOLink = CBuilder.AddSetExtVar(BP_Portal->GeneratedClass, TEXT("LinkedPortal"));
			CBuilder.LinkExec(SetBLink, SetOLink);
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OrangePortal")), TEXT("OrangePortal")), CBuilder.Pin(SetOLink, TEXT("self")));
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("BluePortal")), TEXT("BluePortal")), CBuilder.Pin(SetOLink, TEXT("LinkedPortal")));

			// 服务器端显式刷新两侧视觉（开启 UseRenderTarget = 1.0），客户端由 OnRep_LinkedPortal 自动同步
			CBuilder.StepX();
			auto* RefreshB = CBuilder.AddCall(BP_Portal->GeneratedClass, TEXT("ApplyPortalVisuals"));
			CBuilder.LinkExec(SetOLink, RefreshB);
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("BluePortal")), TEXT("BluePortal")), CBuilder.Pin(RefreshB, TEXT("self")));

			CBuilder.StepX();
			auto* RefreshO = CBuilder.AddCall(BP_Portal->GeneratedClass, TEXT("ApplyPortalVisuals"));
			CBuilder.LinkExec(RefreshB, RefreshO);
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OrangePortal")), TEXT("OrangePortal")), CBuilder.Pin(RefreshO, TEXT("self")));

			CBuilder.StepX();
			auto* CallMulti1 = CBuilder.AddSelfCall(TEXT("Multicast_OnPortalFired"));
			CBuilder.LinkExec(RefreshO, CallMulti1);
			CBuilder.Connect(CBuilder.Pin(EvLinkAndNotify, TEXT("bIsOrange")), CBuilder.Pin(CallMulti1, TEXT("bIsOrange")));
			CBuilder.Connect(CBuilder.Pin(EvLinkAndNotify, TEXT("PortalLoc")), CBuilder.Pin(CallMulti1, TEXT("PortalLoc")));
			CBuilder.Connect(CBuilder.Pin(EvLinkAndNotify, TEXT("PortalRot")), CBuilder.Pin(CallMulti1, TEXT("PortalRot")));

			auto* CallMulti2 = CBuilder.AddSelfCall(TEXT("Multicast_OnPortalFired"));
			CBuilder.Connect(CBuilder.Pin(BrBoth, TEXT("else")), CBuilder.ExecIn(CallMulti2));
			CBuilder.Connect(CBuilder.Pin(EvLinkAndNotify, TEXT("bIsOrange")), CBuilder.Pin(CallMulti2, TEXT("bIsOrange")));
			CBuilder.Connect(CBuilder.Pin(EvLinkAndNotify, TEXT("PortalLoc")), CBuilder.Pin(CallMulti2, TEXT("PortalLoc")));
			CBuilder.Connect(CBuilder.Pin(EvLinkAndNotify, TEXT("PortalRot")), CBuilder.Pin(CallMulti2, TEXT("PortalRot")));
		}

		// 分支：蓝门 vs 橙门
		CBuilder.SetPos(1400, 820);
		auto* BrSide = CBuilder.AddBranch();
		CBuilder.Connect(CastPawn->GetInvalidCastPin(), CBuilder.ExecIn(BrSide));
		CBuilder.Connect(CBuilder.Pin(EvSrvFire, TEXT("bIsOrange")), CBuilder.Pin(BrSide, TEXT("Condition")));

		auto WirePlacePortalSide = [&](UEdGraphPin* InExec, FName PortalVarName, bool bOrangeSide, int32 BaseY)
		{
			CBuilder.SetPos(1700, BaseY);
			auto* GetP = CBuilder.AddGetSelfVar(PortalVarName);
			auto* IsPValid = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
			CBuilder.Connect(CBuilder.Pin(GetP, *PortalVarName.ToString()), CBuilder.Pin(IsPValid, TEXT("Object")));
			auto* BrExists = CBuilder.AddBranch();
			CBuilder.Connect(InExec, CBuilder.ExecIn(BrExists));
			CBuilder.Connect(CBuilder.Pin(IsPValid, TEXT("ReturnValue")), CBuilder.Pin(BrExists, TEXT("Condition")));

			// 已存在：直接移动并通知
			CBuilder.SetPos(2020, BaseY - 80);
			auto* MoveP = CBuilder.AddCall(AActor::StaticClass(), TEXT("K2_SetActorLocationAndRotation"));
			CBuilder.Connect(CBuilder.Pin(BrExists, TEXT("then")), CBuilder.ExecIn(MoveP));
			CBuilder.Connect(CBuilder.Pin(GetP, *PortalVarName.ToString()), CBuilder.Pin(MoveP, TEXT("self")));
			CBuilder.Connect(CBuilder.Pin(SpawnLoc, TEXT("ReturnValue")), CBuilder.Pin(MoveP, TEXT("NewLocation")));
			CBuilder.Connect(CBuilder.Pin(SpawnRot, TEXT("ReturnValue")), CBuilder.Pin(MoveP, TEXT("NewRotation")));
			CBuilder.Pin(MoveP, TEXT("bSweep"))->DefaultValue = TEXT("false");
			CBuilder.Pin(MoveP, TEXT("bTeleport"))->DefaultValue = TEXT("true");

			auto* NotifyMoved = CBuilder.AddSelfCall(TEXT("Internal_LinkAndNotify"));
			CBuilder.LinkExec(MoveP, NotifyMoved);
			CBuilder.Pin(NotifyMoved, TEXT("bIsOrange"))->DefaultValue = bOrangeSide ? TEXT("true") : TEXT("false");
			CBuilder.Connect(CBuilder.Pin(SpawnLoc, TEXT("ReturnValue")), CBuilder.Pin(NotifyMoved, TEXT("PortalLoc")));
			CBuilder.Connect(CBuilder.Pin(SpawnRot, TEXT("ReturnValue")), CBuilder.Pin(NotifyMoved, TEXT("PortalRot")));

			// 不存在：Spawn BP_PortalActor 并复制全部配表参数
			CBuilder.SetPos(2020, BaseY + 120);
			auto* SpawnP = CBuilder.AddSpawnActor(BP_Portal->GeneratedClass);
			CBuilder.Connect(CBuilder.Pin(BrExists, TEXT("else")), CBuilder.ExecIn(SpawnP));
			CBuilder.Connect(CBuilder.Pin(SpawnTf, TEXT("ReturnValue")), CBuilder.Pin(SpawnP, TEXT("SpawnTransform")));

			auto* SetOrangeVar = CBuilder.AddSetExtVar(BP_Portal->GeneratedClass, TEXT("bIsOrange"));
			CBuilder.LinkExec(SpawnP, SetOrangeVar);
			CBuilder.Connect(SpawnP->GetResultPin(), CBuilder.Pin(SetOrangeVar, TEXT("self")));
			CBuilder.Pin(SetOrangeVar, TEXT("bIsOrange"))->DefaultValue = bOrangeSide ? TEXT("true") : TEXT("false");

			UEdGraphPin* LastE = CBuilder.ExecOut(SetOrangeVar);
			for (FName CfgField : {
					TEXT("PortalExitOffset"), TEXT("MomentumMultiplier"), TEXT("MinExitSpeed"),
					TEXT("MaxExitSpeed"), TEXT("TeleportCooldown"), TEXT("FallImmunityDuration"),
					TEXT("PortalScale"), TEXT("EnableSceneCapture")})
			{
				auto* SetCfg = CBuilder.AddSetExtVar(BP_Portal->GeneratedClass, CfgField);
				CBuilder.Connect(LastE, CBuilder.ExecIn(SetCfg));
				CBuilder.Connect(SpawnP->GetResultPin(), CBuilder.Pin(SetCfg, TEXT("self")));
				CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(CfgField), *CfgField.ToString()), CBuilder.Pin(SetCfg, *CfgField.ToString()));
				LastE = CBuilder.ExecOut(SetCfg);
			}

			auto* CallVis = CBuilder.AddCall(BP_Portal->GeneratedClass, TEXT("ApplyPortalVisuals"));
			CBuilder.Connect(LastE, CBuilder.ExecIn(CallVis));
			CBuilder.Connect(SpawnP->GetResultPin(), CBuilder.Pin(CallVis, TEXT("self")));

			auto* SaveRef = CBuilder.AddSetSelfVar(PortalVarName);
			CBuilder.LinkExec(CallVis, SaveRef);
			CBuilder.Connect(SpawnP->GetResultPin(), CBuilder.Pin(SaveRef, *PortalVarName.ToString()));

			auto* NotifyNew = CBuilder.AddSelfCall(TEXT("Internal_LinkAndNotify"));
			CBuilder.LinkExec(SaveRef, NotifyNew);
			CBuilder.Pin(NotifyNew, TEXT("bIsOrange"))->DefaultValue = bOrangeSide ? TEXT("true") : TEXT("false");
			CBuilder.Connect(CBuilder.Pin(SpawnLoc, TEXT("ReturnValue")), CBuilder.Pin(NotifyNew, TEXT("PortalLoc")));
			CBuilder.Connect(CBuilder.Pin(SpawnRot, TEXT("ReturnValue")), CBuilder.Pin(NotifyNew, TEXT("PortalRot")));
		};

		WirePlacePortalSide(CBuilder.Pin(BrSide, TEXT("then")), TEXT("OrangePortal"), true, 640);
		WirePlacePortalSide(CBuilder.Pin(BrSide, TEXT("else")), TEXT("BluePortal"), false, 1120);

		// 6. Server_ClearPortals()
		CBuilder.SetPos(320, 1520);
		auto WireDestroySide = [&](UEdGraphPin* InExec, FName VarName) -> UEdGraphPin*
		{
			auto* GetP = CBuilder.AddGetSelfVar(VarName);
			auto* IsV = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
			CBuilder.Connect(CBuilder.Pin(GetP, *VarName.ToString()), CBuilder.Pin(IsV, TEXT("Object")));
			auto* Br = CBuilder.AddBranch();
			CBuilder.Connect(InExec, CBuilder.ExecIn(Br));
			CBuilder.Connect(CBuilder.Pin(IsV, TEXT("ReturnValue")), CBuilder.Pin(Br, TEXT("Condition")));
			auto* Des = CBuilder.AddCall(AActor::StaticClass(), TEXT("K2_DestroyActor"));
			CBuilder.Connect(CBuilder.Pin(Br, TEXT("then")), CBuilder.ExecIn(Des));
			CBuilder.Connect(CBuilder.Pin(GetP, *VarName.ToString()), CBuilder.Pin(Des, TEXT("self")));
			auto* ClearRef = CBuilder.AddSetSelfVar(VarName);
			CBuilder.LinkExec(Des, ClearRef);
			return CBuilder.Pin(Br, TEXT("else"));
		};
		{
			auto* GetB = CBuilder.AddGetSelfVar(TEXT("BluePortal"));
			auto* IsVB = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
			CBuilder.Connect(CBuilder.Pin(GetB, TEXT("BluePortal")), CBuilder.Pin(IsVB, TEXT("Object")));
			auto* BrB = CBuilder.AddBranch();
			CBuilder.LinkExec(EvClear, BrB);
			CBuilder.Connect(CBuilder.Pin(IsVB, TEXT("ReturnValue")), CBuilder.Pin(BrB, TEXT("Condition")));
			auto* DesB = CBuilder.AddCall(AActor::StaticClass(), TEXT("K2_DestroyActor"));
			CBuilder.Connect(CBuilder.Pin(BrB, TEXT("then")), CBuilder.ExecIn(DesB));
			CBuilder.Connect(CBuilder.Pin(GetB, TEXT("BluePortal")), CBuilder.Pin(DesB, TEXT("self")));
			auto* ClrB = CBuilder.AddSetSelfVar(TEXT("BluePortal"));
			CBuilder.LinkExec(DesB, ClrB);
			CBuilder.LinkExec(ClrB, CBuilder.AddSelfCall(TEXT("Internal_ClearOrange")));
			CBuilder.Connect(CBuilder.Pin(BrB, TEXT("else")), CBuilder.ExecIn(CBuilder.AddSelfCall(TEXT("Internal_ClearOrange"))));

			WireDestroySide(CBuilder.ExecOut(EvClearOrange), TEXT("OrangePortal"));
		}

		// 7. 输入监听：LeftMouseButton (蓝门), RightMouseButton (橙门), R (清除)
		auto WireFireKey = [&](FKey Key, bool bOrangeSide, int32 KeyY)
		{
			CBuilder.SetPos(0, KeyY);
			auto* InKey = CBuilder.AddInputKey(Key, true);
			CBuilder.StepX();
			auto* BrEq = CBuilder.AddBranch();
			CBuilder.Connect(CBuilder.Pin(InKey, TEXT("Pressed")), CBuilder.ExecIn(BrEq));
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("bGunEquipped")), TEXT("bGunEquipped")), CBuilder.Pin(BrEq, TEXT("Condition")));

			CBuilder.StepX();
			auto* Now = CBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("GetGameTimeInSeconds"));
			auto* Sub = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Subtract_FloatFloat"));
			CBuilder.Connect(CBuilder.Pin(Now, TEXT("ReturnValue")), CBuilder.Pin(Sub, TEXT("A")));
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("LastFireTime")), TEXT("LastFireTime")), CBuilder.Pin(Sub, TEXT("B")));
			auto* GeCD = CBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("GreaterEqual_FloatFloat"));
			CBuilder.Connect(CBuilder.Pin(Sub, TEXT("ReturnValue")), CBuilder.Pin(GeCD, TEXT("A")));
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("FireCooldown")), TEXT("FireCooldown")), CBuilder.Pin(GeCD, TEXT("B")));
			auto* BrCD = CBuilder.AddBranch();
			CBuilder.Connect(CBuilder.Pin(BrEq, TEXT("then")), CBuilder.ExecIn(BrCD));
			CBuilder.Connect(CBuilder.Pin(GeCD, TEXT("ReturnValue")), CBuilder.Pin(BrCD, TEXT("Condition")));

			CBuilder.StepX();
			auto* SetLast = CBuilder.AddSetSelfVar(TEXT("LastFireTime"));
			CBuilder.Connect(CBuilder.Pin(BrCD, TEXT("then")), CBuilder.ExecIn(SetLast));
			CBuilder.Connect(CBuilder.Pin(Now, TEXT("ReturnValue")), CBuilder.Pin(SetLast, TEXT("LastFireTime")));

			CBuilder.StepX();
			auto* GetCam = CBuilder.AddGetExtVar(ClsPlayerChar, TEXT("FirstPersonCamera"));
			CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("OwnerChar")), TEXT("OwnerChar")), CBuilder.Pin(GetCam, TEXT("self")));
			auto* CamLoc = CBuilder.AddCall(USceneComponent::StaticClass(), TEXT("K2_GetComponentLocation"));
			CBuilder.Connect(CBuilder.Pin(GetCam, TEXT("FirstPersonCamera")), CBuilder.Pin(CamLoc, TEXT("self")));
			auto* CamFwd = CBuilder.AddCall(USceneComponent::StaticClass(), TEXT("GetForwardVector"));
			CBuilder.Connect(CBuilder.Pin(GetCam, TEXT("FirstPersonCamera")), CBuilder.Pin(CamFwd, TEXT("self")));

			auto* CallSrv = CBuilder.AddSelfCall(TEXT("Server_FirePortal"));
			CBuilder.LinkExec(SetLast, CallSrv);
			CBuilder.Pin(CallSrv, TEXT("bIsOrange"))->DefaultValue = bOrangeSide ? TEXT("true") : TEXT("false");
			CBuilder.Connect(CBuilder.Pin(CamLoc, TEXT("ReturnValue")), CBuilder.Pin(CallSrv, TEXT("CamLoc")));
			CBuilder.Connect(CBuilder.Pin(CamFwd, TEXT("ReturnValue")), CBuilder.Pin(CallSrv, TEXT("CamForward")));
		};
		WireFireKey(EKeys::LeftMouseButton, false, 1840);
		WireFireKey(EKeys::RightMouseButton, true, 2120);

		CBuilder.SetPos(0, 2400);
		auto* InR = CBuilder.AddInputKey(EKeys::R, false);
		auto* BrR = CBuilder.AddBranch();
		CBuilder.Connect(CBuilder.Pin(InR, TEXT("Pressed")), CBuilder.ExecIn(BrR));
		CBuilder.Connect(CBuilder.Pin(CBuilder.AddGetSelfVar(TEXT("bGunEquipped")), TEXT("bGunEquipped")), CBuilder.Pin(BrR, TEXT("Condition")));
		CBuilder.Connect(CBuilder.Pin(BrR, TEXT("then")), CBuilder.ExecIn(CBuilder.AddSelfCall(TEXT("Server_ClearPortals"))));
	}

	// OnRep_OwnerChar / OnRep_OwnerGun -> InitPortalGun
	for (FName RepFn : {TEXT("OnRep_OwnerChar"), TEXT("OnRep_OwnerGun")})
	{
		UK2Node_FunctionEntry* Entry = nullptr;
		UEdGraph* G = AddFunctionGraphWithEntry(BP_Ctrl, RepFn, Entry);
		FBPBuilder FB(BP_Ctrl, G);
		FB.SetPos(260, 0);
		FB.LinkExec(Entry, FB.AddSelfCall(TEXT("InitPortalGun")));
		CBuilder.ErrorCount += FB.ErrorCount;
	}

	if (!CompileAndVerifyBlueprint(BP_Ctrl, CBuilder.ErrorCount))
	{
		return false;
	}

	// =========================================================================
	// 7. 构建 BP_ArsenalManager
	// =========================================================================
	UBlueprint* BP_Mgr = CreateCleanBlueprint(TEXT("/Game/CrossGameArsenal/Blueprints/BP_ArsenalManager"), TEXT("BP_ArsenalManager"), AActor::StaticClass());
	if (!BP_Mgr)
	{
		return false;
	}
	if (AActor* CDO = Cast<AActor>(BP_Mgr->GeneratedClass->GetDefaultObject()))
	{
		CDO->SetReplicates(true);
		CDO->bAlwaysRelevant = true;
	}

	FBPBuilder MBuilder(BP_Mgr, BP_Mgr->UbergraphPages[0]);
	MBuilder.AddMemberVar(TEXT("AttachedCharacters"), PinObj(ClsPlayerChar, EPinContainerType::Array));
	MBuilder.AddMemberVar(TEXT("LoopIdx"), PinInt(), TEXT("0"));
	MBuilder.AddMemberVar(TEXT("CachedActors"), PinObj(ClsPlayerChar, EPinContainerType::Array));

	MBuilder.SetPos(0, 0);
	auto* EvAttach = MBuilder.AddCustomEvent(TEXT("TryAttachToScout"), 0, {{TEXT("InChar"), PinObj(ClsPlayerChar)}});
	MBuilder.SetPos(0, 420);
	auto* EvScan = MBuilder.AddCustomEvent(TEXT("ScanForScouts"));
	MBuilder.SetPos(0, 740);
	auto* EvLoopStep = MBuilder.AddCustomEvent(TEXT("Internal_ScanLoopStep"));

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP_Mgr);
	FKismetEditorUtilities::CompileBlueprint(BP_Mgr, EBlueprintCompileOptions::SkipGarbageCollection);

	{
		MBuilder.SetPos(320, 0);
		auto* IsV = MBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
		MBuilder.Connect(MBuilder.Pin(EvAttach, TEXT("InChar")), MBuilder.Pin(IsV, TEXT("Object")));
		auto* BrV = MBuilder.AddBranch();
		MBuilder.LinkExec(EvAttach, BrV);
		MBuilder.Connect(MBuilder.Pin(IsV, TEXT("ReturnValue")), MBuilder.Pin(BrV, TEXT("Condition")));

		MBuilder.StepX();
		auto* GetArr = MBuilder.AddGetSelfVar(TEXT("AttachedCharacters"));
		auto* ArrContains = MBuilder.AddArrayCall(TEXT("Array_Contains"));
		MBuilder.Connect(MBuilder.Pin(GetArr, TEXT("AttachedCharacters")), ArrContains->GetTargetArrayPin());
		ArrContains->NotifyPinConnectionListChanged(ArrContains->GetTargetArrayPin());
		MBuilder.Connect(MBuilder.Pin(EvAttach, TEXT("InChar")), MBuilder.Pin(ArrContains, TEXT("ItemToFind")));
		auto* BrDup = MBuilder.AddBranch();
		MBuilder.Connect(MBuilder.Pin(BrV, TEXT("then")), MBuilder.ExecIn(BrDup));
		MBuilder.Connect(MBuilder.Pin(ArrContains, TEXT("ReturnValue")), MBuilder.Pin(BrDup, TEXT("Condition")));

		MBuilder.StepX();
		auto* GetInv = MBuilder.AddGetExtVar(ClsPlayerChar, TEXT("InventoryComponent"));
		MBuilder.Connect(MBuilder.Pin(EvAttach, TEXT("InChar")), MBuilder.Pin(GetInv, TEXT("self")));
		auto* GetItem = MBuilder.AddCall(ClsInventory, TEXT("GetItem"));
		MBuilder.Connect(MBuilder.Pin(GetInv, TEXT("InventoryComponent")), MBuilder.Pin(GetItem, TEXT("self")));
		MBuilder.Pin(GetItem, TEXT("Category"))->DefaultValue = TEXT("TraversalTool");

		auto* CastGrapple = MBuilder.AddCast(ClsGrappleGun);
		MBuilder.Connect(MBuilder.Pin(BrDup, TEXT("else")), MBuilder.ExecIn(CastGrapple));
		MBuilder.Connect(MBuilder.Pin(GetItem, TEXT("ReturnValue")), CastGrapple->GetCastSourcePin());

		MBuilder.StepX();
		auto* ArrAdd = MBuilder.AddArrayCall(TEXT("Array_Add"));
		MBuilder.Connect(CastGrapple->GetValidCastPin(), MBuilder.ExecIn(ArrAdd));
		MBuilder.Connect(MBuilder.Pin(GetArr, TEXT("AttachedCharacters")), ArrAdd->GetTargetArrayPin());
		ArrAdd->NotifyPinConnectionListChanged(ArrAdd->GetTargetArrayPin());
		MBuilder.Connect(MBuilder.Pin(EvAttach, TEXT("InChar")), MBuilder.Pin(ArrAdd, TEXT("NewItem")));

		MBuilder.StepX();
		auto* CtrlTf = MBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
		auto* SpawnCtrl = MBuilder.AddSpawnActor(BP_Ctrl->GeneratedClass);
		MBuilder.LinkExec(ArrAdd, SpawnCtrl);
		MBuilder.Connect(MBuilder.Pin(CtrlTf, TEXT("ReturnValue")), MBuilder.Pin(SpawnCtrl, TEXT("SpawnTransform")));
		MBuilder.Connect(MBuilder.Pin(EvAttach, TEXT("InChar")), MBuilder.Pin(SpawnCtrl, TEXT("Owner")));

		MBuilder.StepX();
		auto* SetChar = MBuilder.AddSetExtVar(BP_Ctrl->GeneratedClass, TEXT("OwnerChar"));
		MBuilder.LinkExec(SpawnCtrl, SetChar);
		MBuilder.Connect(SpawnCtrl->GetResultPin(), MBuilder.Pin(SetChar, TEXT("self")));
		MBuilder.Connect(MBuilder.Pin(EvAttach, TEXT("InChar")), MBuilder.Pin(SetChar, TEXT("OwnerChar")));

		MBuilder.StepX();
		auto* SetGun = MBuilder.AddSetExtVar(BP_Ctrl->GeneratedClass, TEXT("OwnerGun"));
		MBuilder.LinkExec(SetChar, SetGun);
		MBuilder.Connect(SpawnCtrl->GetResultPin(), MBuilder.Pin(SetGun, TEXT("self")));
		MBuilder.Connect(CastGrapple->GetCastResultPin(), MBuilder.Pin(SetGun, TEXT("OwnerGun")));

		MBuilder.StepX();
		auto* CallInit = MBuilder.AddCall(BP_Ctrl->GeneratedClass, TEXT("InitPortalGun"));
		MBuilder.LinkExec(SetGun, CallInit);
		MBuilder.Connect(SpawnCtrl->GetResultPin(), MBuilder.Pin(CallInit, TEXT("self")));

		MBuilder.SetPos(320, 420);
		auto* GetAll = MBuilder.AddCall(UGameplayStatics::StaticClass(), TEXT("GetAllActorsOfClass"));
		MBuilder.LinkExec(EvScan, GetAll);
		if (UEdGraphPin* AcPin = MBuilder.Pin(GetAll, TEXT("ActorClass")))
		{
			AcPin->DefaultObject = ClsPlayerChar;
			GetAll->NotifyPinConnectionListChanged(AcPin);
		}

		MBuilder.StepX();
		auto* SetCached = MBuilder.AddSetSelfVar(TEXT("CachedActors"));
		MBuilder.LinkExec(GetAll, SetCached);
		MBuilder.Connect(MBuilder.Pin(GetAll, TEXT("OutActors")), MBuilder.Pin(SetCached, TEXT("CachedActors")));

		MBuilder.StepX();
		auto* ResetIdx = MBuilder.AddSetSelfVar(TEXT("LoopIdx"));
		MBuilder.Pin(ResetIdx, TEXT("LoopIdx"))->DefaultValue = TEXT("0");
		MBuilder.LinkExec(SetCached, ResetIdx);
		MBuilder.LinkExec(ResetIdx, MBuilder.AddSelfCall(TEXT("Internal_ScanLoopStep")));

		MBuilder.SetPos(320, 740);
		auto* GetCache = MBuilder.AddGetSelfVar(TEXT("CachedActors"));
		auto* ArrLen = MBuilder.AddArrayCall(TEXT("Array_Length"));
		MBuilder.Connect(MBuilder.Pin(GetCache, TEXT("CachedActors")), ArrLen->GetTargetArrayPin());
		ArrLen->NotifyPinConnectionListChanged(ArrLen->GetTargetArrayPin());
		auto* GetIdx = MBuilder.AddGetSelfVar(TEXT("LoopIdx"));
		auto* LessLen = MBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Less_IntInt"));
		MBuilder.Connect(MBuilder.Pin(GetIdx, TEXT("LoopIdx")), MBuilder.Pin(LessLen, TEXT("A")));
		MBuilder.Connect(MBuilder.Pin(ArrLen, TEXT("ReturnValue")), MBuilder.Pin(LessLen, TEXT("B")));
		auto* BrLoop = MBuilder.AddBranch();
		MBuilder.LinkExec(EvLoopStep, BrLoop);
		MBuilder.Connect(MBuilder.Pin(LessLen, TEXT("ReturnValue")), MBuilder.Pin(BrLoop, TEXT("Condition")));

		MBuilder.StepX();
		auto* ArrGet = MBuilder.AddArrayCall(TEXT("Array_Get"));
		MBuilder.Connect(MBuilder.Pin(GetCache, TEXT("CachedActors")), ArrGet->GetTargetArrayPin());
		ArrGet->NotifyPinConnectionListChanged(ArrGet->GetTargetArrayPin());
		MBuilder.Connect(MBuilder.Pin(GetIdx, TEXT("LoopIdx")), MBuilder.Pin(ArrGet, TEXT("Index")));

		MBuilder.StepX();
		auto* CallAttach = MBuilder.AddSelfCall(TEXT("TryAttachToScout"));
		MBuilder.Connect(MBuilder.Pin(BrLoop, TEXT("then")), MBuilder.ExecIn(CallAttach));
		MBuilder.Connect(MBuilder.Pin(ArrGet, TEXT("Item")), MBuilder.Pin(CallAttach, TEXT("InChar")));

		MBuilder.StepX();
		auto* AddOne = MBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		MBuilder.Connect(MBuilder.Pin(GetIdx, TEXT("LoopIdx")), MBuilder.Pin(AddOne, TEXT("A")));
		MBuilder.Pin(AddOne, TEXT("B"))->DefaultValue = TEXT("1");
		auto* IncIdx = MBuilder.AddSetSelfVar(TEXT("LoopIdx"));
		MBuilder.LinkExec(CallAttach, IncIdx);
		MBuilder.Connect(MBuilder.Pin(AddOne, TEXT("ReturnValue")), MBuilder.Pin(IncIdx, TEXT("LoopIdx")));
		MBuilder.LinkExec(IncIdx, MBuilder.AddSelfCall(TEXT("Internal_ScanLoopStep")));

		MBuilder.SetPos(0, -260);
		auto* BeginPlay = MBuilder.AddEvent(AActor::StaticClass(), TEXT("ReceiveBeginPlay"));
		MBuilder.StepX();
		auto* BrAuth = MBuilder.AddBranch();
		MBuilder.LinkExec(BeginPlay, BrAuth);
		MBuilder.Connect(MBuilder.Pin(MBuilder.AddCall(AActor::StaticClass(), TEXT("HasAuthority")), TEXT("ReturnValue")), MBuilder.Pin(BrAuth, TEXT("Condition")));

		MBuilder.StepX();
		auto* SetTimer = MBuilder.AddCall(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"));
		MBuilder.Connect(MBuilder.Pin(BrAuth, TEXT("then")), MBuilder.ExecIn(SetTimer));
		MBuilder.Connect(MBuilder.Pin(MBuilder.AddSelf(), TEXT("self")), MBuilder.Pin(SetTimer, TEXT("Object")));
		MBuilder.Pin(SetTimer, TEXT("FunctionName"))->DefaultValue = TEXT("ScanForScouts");
		MBuilder.Pin(SetTimer, TEXT("Time"))->DefaultValue = TEXT("1.5");
		MBuilder.Pin(SetTimer, TEXT("bLooping"))->DefaultValue = TEXT("true");
		MBuilder.Pin(SetTimer, TEXT("InitialStartDelay"))->DefaultValue = TEXT("0.5");
	}

	if (!CompileAndVerifyBlueprint(BP_Mgr, MBuilder.ErrorCount))
	{
		return false;
	}

	// =========================================================================
	// 8. 构建 InitCave（DRG 原生洞穴入口）
	// =========================================================================
	UBlueprint* BP_InitCave = CreateCleanBlueprint(TEXT("/Game/CrossGameArsenal/InitCave"), TEXT("InitCave"), AActor::StaticClass());
	if (!BP_InitCave)
	{
		return false;
	}
	if (AActor* CDO = Cast<AActor>(BP_InitCave->GeneratedClass->GetDefaultObject()))
	{
		CDO->SetReplicates(true);
		CDO->bAlwaysRelevant = true;
	}

	FBPBuilder IBuilder(BP_InitCave, BP_InitCave->UbergraphPages[0]);
	IBuilder.SetPos(0, 0);
	auto* InitBegin = IBuilder.AddEvent(AActor::StaticClass(), TEXT("ReceiveBeginPlay"));
	IBuilder.StepX();
	auto* InitBrAuth = IBuilder.AddBranch();
	IBuilder.LinkExec(InitBegin, InitBrAuth);
	IBuilder.Connect(IBuilder.Pin(IBuilder.AddCall(AActor::StaticClass(), TEXT("HasAuthority")), TEXT("ReturnValue")), IBuilder.Pin(InitBrAuth, TEXT("Condition")));
	IBuilder.StepX();
	auto* MgrTf = IBuilder.AddCall(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
	auto* SpawnMgr = IBuilder.AddSpawnActor(BP_Mgr->GeneratedClass);
	IBuilder.Connect(IBuilder.Pin(InitBrAuth, TEXT("then")), IBuilder.ExecIn(SpawnMgr));
	IBuilder.Connect(IBuilder.Pin(MgrTf, TEXT("ReturnValue")), IBuilder.Pin(SpawnMgr, TEXT("SpawnTransform")));

	if (!CompileAndVerifyBlueprint(BP_InitCave, IBuilder.ErrorCount))
	{
		return false;
	}

	UE_LOG(LogAwesomeBPGen, Log, TEXT("============================================================"));
	UE_LOG(LogAwesomeBPGen, Log, TEXT("[SUCCESS] All v0.2 Scout Portal Gun assets compiled and saved!"));
	UE_LOG(LogAwesomeBPGen, Log, TEXT("============================================================"));
	return true;
}
