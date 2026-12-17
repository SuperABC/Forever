#include "Settings/ForeverGameUserSettings.h"

#include "Engine/Engine.h"
#include "Misc/Paths.h"

UForeverGameUserSettings* UForeverGameUserSettings::Get()
{
	return GEngine ? Cast<UForeverGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

FString UForeverGameUserSettings::GetDefaultScreenshotFolder()
{
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Photos")));
}

FString UForeverGameUserSettings::GetScreenshotFolder() const
{
	return screenshotPath.IsEmpty() ? GetDefaultScreenshotFolder() : screenshotPath;
}

bool UForeverGameUserSettings::FindKeyOverride(FName action, FKey& outKey) const
{
	if (const FKey* found = keyOverrides.Find(action)) {
		if (found->IsValid()) {
			outKey = *found;
			return true;
		}
	}
	return false;
}

FVector2D UForeverGameUserSettings::ApplyMouseLook(const FVector2D& look)
{
	const UForeverGameUserSettings* settings = Get();
	if (!settings) return look;
	return FVector2D(look.X * settings->mouseSensitivity, look.Y * settings->mouseSensitivity * (settings->bInvertMouseY ? -1.f : 1.f));
}

const TArray<FForeverSoundCategory>& UForeverGameUserSettings::GetSoundCategories()
{
	// id和Core的音轨类别对应：手机app放的歌是"phone"(Core的kRequestSourcePhone)，其余音轨和所有不走音轨的声音都是世界。
	static const TArray<FForeverSoundCategory> categories = {
		{ kWorld, TEXT("世界声音") },
		{ TEXT("phone"), TEXT("手机声音") },
	};
	return categories;
}

FString UForeverGameUserSettings::NormalizeCategory(const FString& category)
{
	for (const FForeverSoundCategory& known : GetSoundCategories()) {
		if (category == known.id) return category;
	}
	return kWorld;
}

float UForeverGameUserSettings::GetSoundVolume(const FString& category) const
{
	const float* found = soundVolumes.Find(NormalizeCategory(category));
	return found ? FMath::Clamp(*found, 0.f, 1.f) : 1.f;
}

void UForeverGameUserSettings::SetSoundVolume(const FString& category, float volume)
{
	soundVolumes.Add(NormalizeCategory(category), FMath::Clamp(volume, 0.f, 1.f));
}
