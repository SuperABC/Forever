#include "ForeverWidgetTools.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/Widget.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2_Actions.h"
#include "K2Node_ComponentBoundEvent.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "WidgetBlueprint.h"

DEFINE_LOG_CATEGORY_STATIC(LogForeverWidgetTools, Log, All);

UBlueprint* UForeverWidgetTools::GetOrCreateWidgetBlueprint(const FString& assetPath, UClass* parentClass)
{
	if (!parentClass || !parentClass->IsChildOf(UUserWidget::StaticClass())) {
		UE_LOG(LogForeverWidgetTools, Error, TEXT("GetOrCreateWidgetBlueprint: parent class %s is not a UUserWidget (%s)."), *GetNameSafe(parentClass), *assetPath);
		return nullptr;
	}
	const FString name = FPackageName::GetShortName(assetPath);
	if (UBlueprint* existing = LoadObject<UBlueprint>(nullptr, *(assetPath + TEXT(".") + name), nullptr, LOAD_NoWarn | LOAD_Quiet)) {
		if (!existing->IsA<UWidgetBlueprint>() || existing->ParentClass != parentClass) {
			UE_LOG(LogForeverWidgetTools, Error, TEXT("GetOrCreateWidgetBlueprint: %s exists as %s with parent %s, wanted a widget blueprint with parent %s."),
				*assetPath, *existing->GetClass()->GetName(), *GetNameSafe(existing->ParentClass), *parentClass->GetName());
			return nullptr;
		}
		return existing;
	}
	UPackage* package = CreatePackage(*assetPath);
	UBlueprint* blueprint = FKismetEditorUtilities::CreateBlueprint(parentClass, package, *name, BPTYPE_Normal,
		UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass(), TEXT("ForeverWidgetTools"));
	if (blueprint) {
		FAssetRegistryModule::AssetCreated(blueprint);
		package->MarkPackageDirty();
	}
	return blueprint;
}

void UForeverWidgetTools::ClearWidgets(UBlueprint* blueprint)
{
	UWidgetBlueprint* widgetBlueprint = Cast<UWidgetBlueprint>(blueprint);
	if (!widgetBlueprint || !widgetBlueprint->WidgetTree) return;
	UWidgetTree* tree = widgetBlueprint->WidgetTree;
	TArray<UWidget*> widgets;
	tree->GetAllWidgets(widgets);
	tree->Modify();
	tree->RootWidget = nullptr;
	for (UWidget* widget : widgets) {
		if (!widget) continue;
		const FName name = widget->GetFName();
		// 挪出控件树，名字腾出来给重新生成的同名控件用。
		widget->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		widgetBlueprint->OnVariableRemoved(name);
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(widgetBlueprint);
}

UWidget* UForeverWidgetTools::AddWidget(UBlueprint* blueprint, UClass* widgetClass, FName name, FName parentName)
{
	UWidgetBlueprint* widgetBlueprint = Cast<UWidgetBlueprint>(blueprint);
	if (!widgetBlueprint || !widgetBlueprint->WidgetTree || name.IsNone()) return nullptr;
	if (!widgetClass || !widgetClass->IsChildOf(UWidget::StaticClass()) || widgetClass->HasAnyClassFlags(CLASS_Abstract)) {
		UE_LOG(LogForeverWidgetTools, Error, TEXT("AddWidget: %s is not a usable widget class (%s)."), *GetNameSafe(widgetClass), *name.ToString());
		return nullptr;
	}
	UWidgetTree* tree = widgetBlueprint->WidgetTree;
	if (tree->FindWidget(name)) {
		UE_LOG(LogForeverWidgetTools, Error, TEXT("AddWidget: %s already exists in %s."), *name.ToString(), *blueprint->GetName());
		return nullptr;
	}
	UPanelWidget* parent = nullptr;
	if (parentName.IsNone()) {
		if (tree->RootWidget) {
			UE_LOG(LogForeverWidgetTools, Error, TEXT("AddWidget: %s already has a root widget (%s)."), *blueprint->GetName(), *name.ToString());
			return nullptr;
		}
	}
	else {
		parent = Cast<UPanelWidget>(tree->FindWidget(parentName));
		if (!parent || !parent->CanAddMoreChildren()) {
			UE_LOG(LogForeverWidgetTools, Error, TEXT("AddWidget: parent %s is missing or cannot take another child (%s)."), *parentName.ToString(), *name.ToString());
			return nullptr;
		}
	}

	tree->Modify();
	UWidget* widget = tree->ConstructWidget<UWidget>(widgetClass, name);
	if (!widget) return nullptr;
	widget->bIsVariable = true;
	if (parent) parent->AddChild(widget);
	else tree->RootWidget = widget;
	widgetBlueprint->OnVariableAdded(name);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(widgetBlueprint);
	return widget;
}

FString UForeverWidgetTools::AddWidgetEvent(UBlueprint* blueprint, FName widgetName, FName eventName)
{
	UWidgetBlueprint* widgetBlueprint = Cast<UWidgetBlueprint>(blueprint);
	UEdGraph* graph = widgetBlueprint ? FBlueprintEditorUtils::FindEventGraph(widgetBlueprint) : nullptr;
	if (!graph || !widgetBlueprint->WidgetTree) return FString();
	UWidget* widget = widgetBlueprint->WidgetTree->FindWidget(widgetName);
	if (!widget) {
		UE_LOG(LogForeverWidgetTools, Error, TEXT("AddWidgetEvent: %s has no widget %s."), *blueprint->GetName(), *widgetName.ToString());
		return FString();
	}
	FMulticastDelegateProperty* delegateProperty = FindFProperty<FMulticastDelegateProperty>(widget->GetClass(), eventName);
	if (!delegateProperty) {
		UE_LOG(LogForeverWidgetTools, Error, TEXT("AddWidgetEvent: %s has no event %s."), *widget->GetClass()->GetName(), *eventName.ToString());
		return FString();
	}
	// 控件变量是编译骨架类时才生成的属性(AddWidget里已经标了结构修改，骨架类是新的)。
	FObjectProperty* variableProperty = widgetBlueprint->SkeletonGeneratedClass
		? FindFProperty<FObjectProperty>(widgetBlueprint->SkeletonGeneratedClass, widgetName) : nullptr;
	if (!variableProperty) {
		UE_LOG(LogForeverWidgetTools, Error, TEXT("AddWidgetEvent: %s has no variable for widget %s."), *blueprint->GetName(), *widgetName.ToString());
		return FString();
	}
	const int32 index = graph->Nodes.Num();
	const FVector2D position((index % 6) * 360.0, (index / 6) * 260.0);
	UK2Node_ComponentBoundEvent* node = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_ComponentBoundEvent>(graph, position, EK2NewNodeFlags::None,
		[&](UK2Node_ComponentBoundEvent* event) { event->InitializeComponentBoundEventParams(variableProperty, delegateProperty); });
	return node ? node->NodeGuid.ToString() : FString();
}
