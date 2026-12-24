#include "ForeverBlueprintTools.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/ActorComponent.h"
#include "Components/SceneComponent.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "EdGraphSchema_K2_Actions.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "FileHelpers.h"
#include "GameFramework/Actor.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogForeverBlueprintTools, Log, All);

namespace {
	UEdGraph* EventGraph(UBlueprint* blueprint) {
		return blueprint ? FBlueprintEditorUtils::FindEventGraph(blueprint) : nullptr;
	}

	UEdGraphNode* FindNode(UBlueprint* blueprint, const FString& id) {
		UEdGraph* graph = EventGraph(blueprint);
		FGuid guid;
		if (!graph || !FGuid::Parse(id, guid)) return nullptr;
		for (UEdGraphNode* node : graph->Nodes) {
			if (node && node->NodeGuid == guid) return node;
		}
		return nullptr;
	}

	// 新节点按创建顺序排成网格，能看就行。
	FVector2D NextPosition(UEdGraph* graph) {
		const int32 index = graph->Nodes.Num();
		return FVector2D((index % 6) * 360.0, (index / 6) * 260.0);
	}

	FString NodeId(UEdGraphNode* node) {
		return node ? node->NodeGuid.ToString() : FString();
	}

	bool MakePinType(const FString& typeText, FEdGraphPinType& outType) {
		FString type = typeText.TrimStartAndEnd().ToLower();
		outType = FEdGraphPinType();
		if (type.EndsWith(TEXT("[]"))) {
			outType.ContainerType = EPinContainerType::Array;
			type.LeftChopInline(2);
		}
		if (type == TEXT("bool")) outType.PinCategory = UEdGraphSchema_K2::PC_Boolean;
		else if (type == TEXT("int")) outType.PinCategory = UEdGraphSchema_K2::PC_Int;
		else if (type == TEXT("float")) { outType.PinCategory = UEdGraphSchema_K2::PC_Real; outType.PinSubCategory = UEdGraphSchema_K2::PC_Double; }
		else if (type == TEXT("name")) outType.PinCategory = UEdGraphSchema_K2::PC_Name;
		else if (type == TEXT("string")) outType.PinCategory = UEdGraphSchema_K2::PC_String;
		else if (type == TEXT("vector")) { outType.PinCategory = UEdGraphSchema_K2::PC_Struct; outType.PinSubCategoryObject = TBaseStructure<FVector>::Get(); }
		else if (type == TEXT("rotator")) { outType.PinCategory = UEdGraphSchema_K2::PC_Struct; outType.PinSubCategoryObject = TBaseStructure<FRotator>::Get(); }
		else return false;
		return true;
	}
}

UBlueprint* UForeverBlueprintTools::GetOrCreateBlueprint(const FString& assetPath, UClass* parentClass)
{
	if (!parentClass) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("GetOrCreateBlueprint: parent class is null (%s)."), *assetPath);
		return nullptr;
	}
	const FString name = FPackageName::GetShortName(assetPath);
	if (UBlueprint* existing = LoadObject<UBlueprint>(nullptr, *(assetPath + TEXT(".") + name), nullptr, LOAD_NoWarn | LOAD_Quiet)) {
		if (existing->ParentClass != parentClass) {
			UE_LOG(LogForeverBlueprintTools, Error, TEXT("GetOrCreateBlueprint: %s exists with parent %s, wanted %s."),
				*assetPath, *GetNameSafe(existing->ParentClass), *parentClass->GetName());
			return nullptr;
		}
		return existing;
	}
	UPackage* package = CreatePackage(*assetPath);
	UBlueprint* blueprint = FKismetEditorUtilities::CreateBlueprint(parentClass, package, *name, BPTYPE_Normal,
		UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass(), TEXT("ForeverBlueprintTools"));
	if (blueprint) {
		FAssetRegistryModule::AssetCreated(blueprint);
		package->MarkPackageDirty();
	}
	return blueprint;
}

UObject* UForeverBlueprintTools::AddComponent(UBlueprint* blueprint, UClass* componentClass, FName name, FName attachParent, FName socket)
{
	if (!blueprint || !blueprint->SimpleConstructionScript || !componentClass || name.IsNone()) return nullptr;
	USimpleConstructionScript* scs = blueprint->SimpleConstructionScript;
	USCS_Node* node = scs->FindSCSNode(name);
	if (node && node->ComponentClass != componentClass) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("AddComponent: %s already exists with class %s."), *name.ToString(), *GetNameSafe(node->ComponentClass));
		return nullptr;
	}
	if (!node) {
		node = scs->CreateNode(componentClass, name);
		USCS_Node* parentNode = attachParent.IsNone() ? nullptr : scs->FindSCSNode(attachParent);
		if (parentNode) {
			parentNode->AddChildNode(node);
		}
		else {
			// 不指定挂到哪、而蓝图的根还是新建Actor蓝图自带的占位DefaultSceneRoot(下面没挂东西)：新组件是场景组件就顶替它当根。
			// 弹射物这类Actor要求根组件就是碰撞体(UProjectileMovementComponent移动的是根组件)。
			USCS_Node* defaultRoot = scs->GetDefaultSceneRootNode();
			if (attachParent.IsNone() && defaultRoot && defaultRoot->GetChildNodes().Num() == 0
				&& componentClass->IsChildOf(USceneComponent::StaticClass())) {
				scs->RemoveNode(defaultRoot, /*bValidateSceneRootNodes=*/false); // 不校验：否则马上又补一个占位根
			}
			scs->AddNode(node);
			// 挂到父类C++里的组件上：按名字在类默认对象里找。
			if (!attachParent.IsNone()) {
				const USceneComponent* native = Cast<USceneComponent>(GetInheritedComponent(blueprint, attachParent));
				if (!native) {
					UE_LOG(LogForeverBlueprintTools, Error, TEXT("AddComponent: attach parent %s not found for %s."), *attachParent.ToString(), *name.ToString());
					return nullptr;
				}
				node->SetParent(native);
			}
		}
	}
	node->AttachToName = socket;
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(blueprint);
	return node->ComponentTemplate;
}

UObject* UForeverBlueprintTools::GetInheritedComponent(UBlueprint* blueprint, FName name)
{
	if (!blueprint || !blueprint->GeneratedClass) return nullptr;
	AActor* defaults = Cast<AActor>(blueprint->GeneratedClass->GetDefaultObject());
	if (!defaults) return nullptr;
	TInlineComponentArray<UActorComponent*> components;
	defaults->GetComponents(components);
	for (UActorComponent* component : components) {
		if (component && component->GetFName() == name) return component;
	}
	return nullptr;
}

bool UForeverBlueprintTools::AddVariable(UBlueprint* blueprint, FName name, const FString& type, const FString& defaultValue)
{
	if (!blueprint || name.IsNone()) return false;
	FEdGraphPinType pinType;
	if (!MakePinType(type, pinType)) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("AddVariable: unknown type %s for %s."), *type, *name.ToString());
		return false;
	}
	if (FBlueprintEditorUtils::FindNewVariableIndex(blueprint, name) != INDEX_NONE) {
		FBlueprintEditorUtils::RemoveMemberVariable(blueprint, name);
	}
	if (!FBlueprintEditorUtils::AddMemberVariable(blueprint, name, pinType, defaultValue)) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("AddVariable: failed to add %s."), *name.ToString());
		return false;
	}
	return true;
}

void UForeverBlueprintTools::ClearEventGraph(UBlueprint* blueprint)
{
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph) return;
	const TArray<UEdGraphNode*> nodes = graph->Nodes;
	for (UEdGraphNode* node : nodes) {
		if (node) FBlueprintEditorUtils::RemoveNode(blueprint, node, /*bDontRecompile=*/true);
	}
}

FString UForeverBlueprintTools::AddEvent(UBlueprint* blueprint, FName functionName)
{
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph || !blueprint->ParentClass) return FString();
	UFunction* function = blueprint->ParentClass->FindFunctionByName(functionName);
	if (!function) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("AddEvent: %s has no function %s."), *blueprint->ParentClass->GetName(), *functionName.ToString());
		return FString();
	}
	UClass* owner = function->GetOwnerClass();
	UK2Node_Event* node = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_Event>(graph, NextPosition(graph), EK2NewNodeFlags::None,
		[&](UK2Node_Event* event) {
			event->EventReference.SetExternalMember(functionName, owner);
			event->bOverrideFunction = true;
		});
	return NodeId(node);
}

FString UForeverBlueprintTools::AddCall(UBlueprint* blueprint, UClass* ownerClass, FName functionName)
{
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph || !ownerClass) return FString();
	UFunction* function = ownerClass->FindFunctionByName(functionName);
	if (!function) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("AddCall: %s has no function %s."), *ownerClass->GetName(), *functionName.ToString());
		return FString();
	}
	UK2Node_CallFunction* node = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_CallFunction>(graph, NextPosition(graph), EK2NewNodeFlags::None,
		[&](UK2Node_CallFunction* call) { call->SetFromFunction(function); });
	return NodeId(node);
}

FString UForeverBlueprintTools::AddVariableGet(UBlueprint* blueprint, FName name)
{
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph) return FString();
	UK2Node_VariableGet* node = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableGet>(graph, NextPosition(graph), EK2NewNodeFlags::None,
		[&](UK2Node_VariableGet* get) { get->VariableReference.SetSelfMember(name); });
	return NodeId(node);
}

FString UForeverBlueprintTools::AddVariableSet(UBlueprint* blueprint, FName name)
{
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph) return FString();
	UK2Node_VariableSet* node = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableSet>(graph, NextPosition(graph), EK2NewNodeFlags::None,
		[&](UK2Node_VariableSet* set) { set->VariableReference.SetSelfMember(name); });
	return NodeId(node);
}

FString UForeverBlueprintTools::AddPropertyGet(UBlueprint* blueprint, UClass* ownerClass, FName name)
{
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph || !ownerClass) return FString();
	if (!ownerClass->FindPropertyByName(name)) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("AddPropertyGet: %s has no property %s."), *ownerClass->GetName(), *name.ToString());
		return FString();
	}
	UK2Node_VariableGet* node = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableGet>(graph, NextPosition(graph), EK2NewNodeFlags::None,
		[&](UK2Node_VariableGet* get) { get->VariableReference.SetExternalMember(name, ownerClass); });
	return NodeId(node);
}

FString UForeverBlueprintTools::AddPropertySet(UBlueprint* blueprint, UClass* ownerClass, FName name)
{
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph || !ownerClass) return FString();
	if (!ownerClass->FindPropertyByName(name)) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("AddPropertySet: %s has no property %s."), *ownerClass->GetName(), *name.ToString());
		return FString();
	}
	UK2Node_VariableSet* node = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_VariableSet>(graph, NextPosition(graph), EK2NewNodeFlags::None,
		[&](UK2Node_VariableSet* set) { set->VariableReference.SetExternalMember(name, ownerClass); });
	return NodeId(node);
}

FString UForeverBlueprintTools::AddBranch(UBlueprint* blueprint)
{
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph) return FString();
	return NodeId(FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_IfThenElse>(graph, NextPosition(graph), EK2NewNodeFlags::None));
}

FString UForeverBlueprintTools::AddSequence(UBlueprint* blueprint, int32 outputs)
{
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph) return FString();
	UK2Node_ExecutionSequence* node = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_ExecutionSequence>(graph, NextPosition(graph), EK2NewNodeFlags::None);
	// 默认两个输出，不够就加。
	for (int32 i = 2; node && i < outputs; i++) node->AddInputPin();
	return NodeId(node);
}

FString UForeverBlueprintTools::AddForEachLoop(UBlueprint* blueprint)
{
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph) return FString();
	UBlueprint* macros = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
	UEdGraph* macroGraph = nullptr;
	if (macros) {
		for (UEdGraph* candidate : macros->MacroGraphs) {
			if (candidate && candidate->GetFName() == TEXT("ForEachLoop")) {
				macroGraph = candidate;
				break;
			}
		}
	}
	if (!macroGraph) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("AddForEachLoop: ForEachLoop macro not found in StandardMacros"));
		return FString();
	}
	UK2Node_MacroInstance* node = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_MacroInstance>(graph, NextPosition(graph), EK2NewNodeFlags::None,
		[macroGraph](UK2Node_MacroInstance* instance) { instance->SetMacroGraph(macroGraph); });
	return NodeId(node);
}

bool UForeverBlueprintTools::Connect(UBlueprint* blueprint, const FString& fromNode, FName fromPin, const FString& toNode, FName toPin)
{
	UEdGraphNode* from = FindNode(blueprint, fromNode);
	UEdGraphNode* to = FindNode(blueprint, toNode);
	UEdGraphPin* output = from ? from->FindPin(fromPin, EGPD_Output) : nullptr;
	UEdGraphPin* input = to ? to->FindPin(toPin, EGPD_Input) : nullptr;
	if (!output || !input) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("Connect: pin not found: %s.%s -> %s.%s (%s / %s)"),
			from ? *from->GetNodeTitle(ENodeTitleType::ListView).ToString() : TEXT("?"), *fromPin.ToString(),
			to ? *to->GetNodeTitle(ENodeTitleType::ListView).ToString() : TEXT("?"), *toPin.ToString(),
			output ? TEXT("output ok") : TEXT("no such output"), input ? TEXT("input ok") : TEXT("no such input"));
		return false;
	}
	if (!GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(output, input)) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("Connect: cannot connect %s.%s -> %s.%s"),
			*from->GetNodeTitle(ENodeTitleType::ListView).ToString(), *fromPin.ToString(),
			*to->GetNodeTitle(ENodeTitleType::ListView).ToString(), *toPin.ToString());
		return false;
	}
	return true;
}

bool UForeverBlueprintTools::SetPinDefault(UBlueprint* blueprint, const FString& node, FName pin, const FString& value)
{
	UEdGraphNode* target = FindNode(blueprint, node);
	UEdGraphPin* input = target ? target->FindPin(pin, EGPD_Input) : nullptr;
	if (!input) {
		UE_LOG(LogForeverBlueprintTools, Error, TEXT("SetPinDefault: no input pin %s on %s."), *pin.ToString(),
			target ? *target->GetNodeTitle(ENodeTitleType::ListView).ToString() : TEXT("?"));
		return false;
	}
	const UEdGraphSchema_K2* schema = GetDefault<UEdGraphSchema_K2>();
	const FName category = input->PinType.PinCategory;
	if (category == UEdGraphSchema_K2::PC_Object || category == UEdGraphSchema_K2::PC_Class
		|| category == UEdGraphSchema_K2::PC_SoftObject || category == UEdGraphSchema_K2::PC_SoftClass) {
		UObject* object = StaticLoadObject(UObject::StaticClass(), nullptr, *value);
		if (!object) {
			UE_LOG(LogForeverBlueprintTools, Error, TEXT("SetPinDefault: cannot load %s for pin %s."), *value, *pin.ToString());
			return false;
		}
		schema->TrySetDefaultObject(*input, object);
	}
	else {
		schema->TrySetDefaultValue(*input, value);
	}
	return true;
}

TArray<FString> UForeverBlueprintTools::GetPins(UBlueprint* blueprint, const FString& node)
{
	TArray<FString> result;
	if (UEdGraphNode* target = FindNode(blueprint, node)) {
		for (UEdGraphPin* pin : target->Pins) {
			if (!pin) continue;
			result.Add(FString::Printf(TEXT("%s (%s, %s)"), *pin->PinName.ToString(),
				pin->Direction == EGPD_Input ? TEXT("in") : TEXT("out"), *UEdGraphSchema_K2::TypeToText(pin->PinType).ToString()));
		}
	}
	return result;
}

FString UForeverBlueprintTools::CompileAndSave(UBlueprint* blueprint)
{
	if (!blueprint) return TEXT("Error: blueprint is null");
	FCompilerResultsLog results;
	results.bSilentMode = true;
	FKismetEditorUtilities::CompileBlueprint(blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &results);
	FString text;
	for (const TSharedRef<FTokenizedMessage>& message : results.Messages) {
		const EMessageSeverity::Type severity = message->GetSeverity();
		if (severity > EMessageSeverity::Warning) continue; // Info及以下不要
		const TCHAR* prefix = severity <= EMessageSeverity::Error ? TEXT("Error: ") : TEXT("Warning: ");
		text += prefix + message->ToText().ToString() + TEXT("\n");
	}
	if (results.NumErrors > 0 || blueprint->Status == BS_Error) {
		if (text.IsEmpty()) text = TEXT("Error: blueprint failed to compile\n");
		return text;
	}
	blueprint->MarkPackageDirty();
	if (!UEditorLoadingAndSavingUtils::SavePackages({ blueprint->GetOutermost() }, /*bOnlyDirty=*/false)) {
		text += TEXT("Error: failed to save package\n");
	}
	return text;
}

FString UForeverBlueprintTools::DumpEventGraph(UBlueprint* blueprint)
{
	FString text;
	UEdGraph* graph = EventGraph(blueprint);
	if (!graph) return text;
	TMap<UEdGraphNode*, int32> index;
	for (int32 i = 0; i < graph->Nodes.Num(); i++) index.Add(graph->Nodes[i], i);
	for (int32 i = 0; i < graph->Nodes.Num(); i++) {
		UEdGraphNode* node = graph->Nodes[i];
		if (!node) continue;
		text += FString::Printf(TEXT("[%d] %s\n"), i, *node->GetNodeTitle(ENodeTitleType::ListView).ToString().Replace(TEXT("\n"), TEXT(" ")));
		for (UEdGraphPin* pin : node->Pins) {
			if (!pin || pin->bHidden) continue;
			FString links;
			for (UEdGraphPin* other : pin->LinkedTo) {
				if (!other || !other->GetOwningNodeUnchecked()) continue;
				links += FString::Printf(TEXT(" [%d].%s"), index.FindRef(other->GetOwningNode()), *other->PinName.ToString());
			}
			if (pin->Direction == EGPD_Output) {
				if (!links.IsEmpty()) text += FString::Printf(TEXT("    out %s ->%s\n"), *pin->PinName.ToString(), *links);
			}
			else if (!links.IsEmpty()) {
				text += FString::Printf(TEXT("    in  %s <-%s\n"), *pin->PinName.ToString(), *links);
			}
			else if (!pin->DefaultValue.IsEmpty() || pin->DefaultObject) {
				text += FString::Printf(TEXT("    in  %s = %s\n"), *pin->PinName.ToString(),
					pin->DefaultObject ? *pin->DefaultObject->GetPathName() : *pin->DefaultValue);
			}
		}
	}
	return text;
}

int32 UForeverBlueprintTools::SetNodeProperty(UBlueprint* blueprint, const FString& nodeClassName, const FString& propertyName, const FString& value)
{
	if (!blueprint) return 0;
	TArray<UEdGraph*> graphs;
	blueprint->GetAllGraphs(graphs);
	int32 changed = 0;
	for (UEdGraph* graph : graphs) {
		if (!graph) continue;
		for (UEdGraphNode* node : graph->Nodes) {
			if (!node || node->GetClass()->GetName() != nodeClassName) continue;
			void* container = node;
			FProperty* property = node->GetClass()->FindPropertyByName(FName(*propertyName));
			if (!property) {
				FStructProperty* inner = CastField<FStructProperty>(node->GetClass()->FindPropertyByName(TEXT("Node")));
				if (!inner) continue;
				container = inner->ContainerPtrToValuePtr<void>(node);
				property = inner->Struct->FindPropertyByName(FName(*propertyName));
			}
			if (!property) continue;
			node->Modify();
			if (property->ImportText_Direct(*value, property->ContainerPtrToValuePtr<void>(container), node, PPF_None)) changed++;
		}
	}
	if (changed > 0) FBlueprintEditorUtils::MarkBlueprintAsModified(blueprint);
	return changed;
}

int32 UForeverBlueprintTools::ReplaceInPinDefaults(UBlueprint* blueprint, const FString& from, const FString& to)
{
	if (!blueprint || from.IsEmpty()) return 0;
	TArray<UEdGraph*> graphs;
	blueprint->GetAllGraphs(graphs);
	int32 changed = 0;
	for (UEdGraph* graph : graphs) {
		if (!graph) continue;
		for (UEdGraphNode* node : graph->Nodes) {
			if (!node) continue;
			for (UEdGraphPin* pin : node->Pins) {
				if (!pin || pin->Direction != EGPD_Input || !pin->DefaultValue.Contains(from)) continue;
				const FString value = pin->DefaultValue.Replace(*from, *to);
				pin->GetSchema()->TrySetDefaultValue(*pin, value);
				changed++;
			}
		}
	}
	if (changed > 0) FBlueprintEditorUtils::MarkBlueprintAsModified(blueprint);
	return changed;
}
