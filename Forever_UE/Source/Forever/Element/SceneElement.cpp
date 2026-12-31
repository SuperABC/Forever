#include "Element/SceneElement.h"

FSceneElementRange ASceneElement::GetRange(const UClass* actorClass)
{
	FSceneElementRange range;
	if (!actorClass || !actorClass->IsChildOf(ASceneElement::StaticClass())) return range;
	const ASceneElement* defaults = actorClass->GetDefaultObject<ASceneElement>();
	if (!defaults || defaults->loadDistance == 0.f) return range;
	range.bCustom = true;
	if (defaults->loadDistance < 0.f) {
		range.bAlways = true;
		return range;
	}
	range.load = defaults->loadDistance;
	range.unload = defaults->unloadDistance > range.load ? defaults->unloadDistance : range.load * 1.15f;
	return range;
}
