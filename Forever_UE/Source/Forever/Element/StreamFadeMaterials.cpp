#include "Element/StreamFadeMaterials.h"

#include "Components/MeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneTypes.h"
#include "TimerManager.h"

namespace {
	const TCHAR* const kFadeFolder = TEXT("/Game/Asset/Core/Common/Material/Fade/");
	constexpr double kIdleSeconds = 30.0;

	// 有专门模板的父材质：参数名和原材质完全一样，直接整套照抄。键是材质包路径。
	const TCHAR* FindDedicatedTemplate(const FString& basePackage)
	{
		static const TMap<FString, const TCHAR*> dedicated = {
			{ TEXT("/InterchangeAssets/gltf/M_Default"), TEXT("Gltf") }, // 引擎导入glTF用的父材质
			{ TEXT("/Game/Asset/Core/Characters/Mannequins/Materials/M_Mannequin"), TEXT("Mannequin") },
			{ TEXT("/Game/Asset/Core/Vehicle/Material/M_VehicleLamp"), TEXT("VehicleLamp") },
		};
		const TCHAR* const* found = dedicated.Find(basePackage);
		return found ? *found : nullptr;
	}

	enum class ETextureRole : uint8 { None, Color, Normal, Roughness, Metallic, Packed, Emissive, Opacity };

	// 打包贴图里粗糙度/金属度各在哪个通道。
	struct FPackedChannels { FLinearColor roughness = FLinearColor::Green; FLinearColor metallic = FLinearColor::Blue; };

	// 按下划线/空格/大小写边界拆成小写单词："T_T34_Hull_BC"->t,t34,hull,bc；"BaseColorTexture"->base,color,texture。
	TArray<FString> SplitWords(const FString& name)
	{
		TArray<FString> words;
		FString word;
		for (int32 i = 0; i < name.Len(); i++) {
			const TCHAR c = name[i];
			if (!FChar::IsAlnum(c)) {
				if (!word.IsEmpty()) words.Add(word.ToLower());
				word.Reset();
				continue;
			}
			if (!word.IsEmpty() && FChar::IsUpper(c) && FChar::IsLower(name[i - 1])) {
				words.Add(word.ToLower());
				word.Reset();
			}
			word.AppendChar(c);
		}
		if (!word.IsEmpty()) words.Add(word.ToLower());
		return words;
	}

	bool HasWord(const TArray<FString>& words, std::initializer_list<const TCHAR*> candidates)
	{
		for (const TCHAR* candidate : candidates) if (words.Contains(candidate)) return true;
		return false;
	}

	// 附加层(划痕、灰尘、闪片……)：不是主颜色/主贴图，别的都找不到时才用。
	bool IsSecondary(const FString& name)
	{
		const FString lower = name.ToLower();
		for (const TCHAR* word : { TEXT("detail"), TEXT("flake"), TEXT("scratch"), TEXT("dirt"), TEXT("dust"), TEXT("rust"), TEXT("decal"),
			TEXT("coat"), TEXT("sheen"), TEXT("specular"), TEXT("fresnel"), TEXT("rim"), TEXT("subsurface"), TEXT("transmission"), TEXT("iridescence"), TEXT("noise") }) {
			if (lower.Contains(word)) return true;
		}
		return false;
	}

	ETextureRole RoleByName(const FString& name, bool bSRGB, FPackedChannels& outChannels)
	{
		const TArray<FString> words = SplitWords(name);
		const FString lower = name.ToLower();
		if (lower.Contains(TEXT("emissi")) || lower.Contains(TEXT("glow")) || HasWord(words, { TEXT("e"), TEXT("em") })) return ETextureRole::Emissive;
		// 打包贴图先认，"MetallicRoughness"不能当成单独的金属度。
		if (HasWord(words, { TEXT("rma"), TEXT("rmao") })) { outChannels = { FLinearColor::Red, FLinearColor::Green }; return ETextureRole::Packed; }
		if (HasWord(words, { TEXT("mra"), TEXT("mrao"), TEXT("mro") })) { outChannels = { FLinearColor::Green, FLinearColor::Red }; return ETextureRole::Packed; }
		if (HasWord(words, { TEXT("orm"), TEXT("arm"), TEXT("aorm") })
			|| (lower.Contains(TEXT("rough")) && lower.Contains(TEXT("metal")))) { outChannels = FPackedChannels(); return ETextureRole::Packed; }
		if (lower.Contains(TEXT("rough")) || HasWord(words, { TEXT("r"), TEXT("rgh") })) return bSRGB ? ETextureRole::None : ETextureRole::Roughness;
		if (lower.Contains(TEXT("metal")) || HasWord(words, { TEXT("m"), TEXT("mtl") })) return bSRGB ? ETextureRole::None : ETextureRole::Metallic;
		if (lower.Contains(TEXT("opacity")) || lower.Contains(TEXT("alphamask")) || HasWord(words, { TEXT("o"), TEXT("alpha") })) return ETextureRole::Opacity;
		if (lower.Contains(TEXT("albedo")) || lower.Contains(TEXT("diffuse")) || lower.Contains(TEXT("color")) || lower.Contains(TEXT("colour"))
			|| HasWord(words, { TEXT("bc"), TEXT("d"), TEXT("c"), TEXT("diff"), TEXT("col"), TEXT("alb"), TEXT("base") })) return bSRGB ? ETextureRole::Color : ETextureRole::None;
		return ETextureRole::None;
	}

	struct FFoundTexture {
		UTexture* texture = nullptr;
		int32 score = -1; // 同一个用途有好几张时取分高的
		void Offer(UTexture* candidate, int32 candidateScore) { if (candidateScore > score) { texture = candidate; score = candidateScore; } }
	};

	// 颜色参数像不像主颜色，越大越像，-1=不是。
	int32 ScoreColorName(const FString& name)
	{
		const FString lower = name.ToLower();
		if (lower.Contains(TEXT("emissi")) || lower.Contains(TEXT("glow"))) return -1;
		int32 score = -1;
		if (lower.Contains(TEXT("basecolor")) || lower.Contains(TEXT("base color")) || lower.Contains(TEXT("base_color")) || lower.Contains(TEXT("albedo")) || lower.Contains(TEXT("diffuse"))) score = 100;
		else if (lower.Contains(TEXT("paint")) || lower.Contains(TEXT("body")) || lower.Contains(TEXT("main"))) score = 80;
		else if (lower.Contains(TEXT("tint"))) score = 60;
		else if (lower.Contains(TEXT("color")) || lower.Contains(TEXT("colour"))) score = 40;
		return score > 0 && IsSecondary(name) ? score / 10 : score;
	}
}

bool UStreamFadeMaterials::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

UMaterialInterface* UStreamFadeMaterials::LoadTemplate(const FString& name)
{
	if (const TObjectPtr<UMaterialInterface>* found = templates.Find(name)) return *found;
	UMaterialInterface* loaded = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s%s.%s"), kFadeFolder, *name, *name));
	if (!loaded) UE_LOG(LogTemp, Warning, TEXT("UStreamFadeMaterials: 渐变模板 %s 加载失败，用到它的模型不渐变(重新运行 Tools/Internal/StreamFade/build_fade_materials.py)"), *name);
	templates.Add(name, loaded);
	return loaded;
}

void UStreamFadeMaterials::WarmUp()
{
	for (const TCHAR* family : { TEXT("Generic"), TEXT("Gltf") }) {
		for (const TCHAR* kind : { TEXT("Opaque"), TEXT("Opaque_DS"), TEXT("Translucent"), TEXT("Translucent_DS") }) {
			LoadTemplate(FString::Printf(TEXT("MI_Fade_%s_%s"), family, kind));
		}
	}
	for (const TCHAR* family : { TEXT("Mannequin"), TEXT("VehicleLamp") }) LoadTemplate(FString::Printf(TEXT("MI_Fade_%s_Opaque"), family));
}

void UStreamFadeMaterials::PrecacheOn(UMeshComponent* mesh)
{
	if (!mesh || mesh->GetNumMaterials() == 0) return;
	UMaterialInterface* original = mesh->OverrideMaterials.IsValidIndex(0) ? mesh->OverrideMaterials[0].Get() : nullptr;
	for (const TPair<FString, TObjectPtr<UMaterialInterface>>& pair : templates) if (pair.Value) mesh->SetMaterial(0, pair.Value);
	mesh->SetMaterial(0, original);
}

UMaterialInterface* UStreamFadeMaterials::Acquire(UMaterialInterface* source)
{
	if (!source) return nullptr;
	if (FStreamFadeEntry* entry = entries.Find(source)) {
		entry->users++;
		return entry->fade;
	}
	UMaterialInstanceDynamic* fade = MakeFade(source);
	if (!fade) return nullptr;
	FStreamFadeEntry& entry = entries.Add(source);
	entry.fade = fade;
	entry.users = 1;
	return fade;
}

void UStreamFadeMaterials::Release(UMaterialInterface* source)
{
	FStreamFadeEntry* entry = entries.Find(source);
	if (!entry || --entry->users > 0) return;
	// 动态材质(市民头像等)每个Actor自己一份，不会再有人来借，马上丢掉。
	if (Cast<UMaterialInstanceDynamic>(source)) {
		entries.Remove(source);
		return;
	}
	entry->idleSince = GetWorld()->GetTimeSeconds();
	FTimerManager& timers = GetWorld()->GetTimerManager();
	if (!timers.IsTimerActive(releaseTimer)) timers.SetTimer(releaseTimer, this, &UStreamFadeMaterials::ReleaseIdle, 10.f, true);
}

void UStreamFadeMaterials::ReleaseIdle()
{
	const double now = GetWorld()->GetTimeSeconds();
	bool bAnyIdle = false;
	for (auto it = entries.CreateIterator(); it; ++it) {
		if (it.Value().users > 0) continue;
		if (now - it.Value().idleSince >= kIdleSeconds) it.RemoveCurrent();
		else bAnyIdle = true;
	}
	if (!bAnyIdle) GetWorld()->GetTimerManager().ClearTimer(releaseTimer);
}

UMaterialInstanceDynamic* UStreamFadeMaterials::MakeFade(UMaterialInterface* source)
{
	const UMaterial* base = source->GetMaterial();
	if (!base || base->MaterialDomain != MD_Surface) return nullptr;
	const bool bTranslucent = IsTranslucentBlendMode(source->GetBlendMode());
	const TCHAR* dedicated = FindDedicatedTemplate(base->GetOutermost()->GetName());
	FString name = FString::Printf(TEXT("MI_Fade_%s_%s"), dedicated ? dedicated : TEXT("Generic"), bTranslucent ? TEXT("Translucent") : TEXT("Opaque"));
	const bool bHasSides = !dedicated || FCString::Strcmp(dedicated, TEXT("Gltf")) == 0; // 其余专用模板照原材质固定了单/双面
	if (bHasSides && source->IsTwoSided()) name += TEXT("_DS");
	UMaterialInterface* fadeTemplate = LoadTemplate(name);
	if (!fadeTemplate) return nullptr;

	UMaterialInstanceDynamic* fade = UMaterialInstanceDynamic::Create(fadeTemplate, this);
	if (dedicated) fade->CopyMaterialUniformParameters(source);
	else FillGeneric(fade, source);
	if (dedicated && source->GetBlendMode() == BLEND_Masked) {
		// 原来就有镂空的：模板里保留原来的遮罩。
		fade->SetScalarParameterValue(TEXT("FadeUseMask"), 1.f);
		fade->SetScalarParameterValue(TEXT("FadeMaskClip"), source->GetOpacityMaskClipValue());
	}
	return fade;
}

void UStreamFadeMaterials::FillGeneric(UMaterialInstanceDynamic* fade, UMaterialInterface* source)
{
	const bool bTranslucent = IsTranslucentBlendMode(source->GetBlendMode());
	const bool bMasked = source->GetBlendMode() == BLEND_Masked;
	const bool bUnlit = source->GetShadingModels().HasShadingModel(MSM_Unlit);

	// ---- 贴图：有参数名的先看参数名，再看贴图资产名；写死在材质里的只有资产名 ----
	FFoundTexture color, normal, roughness, metallic, packed, emissive, opacity, anyColor;
	FPackedChannels packedChannels;
	auto consider = [&](UTexture* texture, const FString& paramName) {
		// 虚拟贴图不能填进普通的贴图参数；只认2D贴图。
		if (!texture || !texture->IsA<UTexture2D>() || texture->VirtualTextureStreaming) return;
		// 引擎自带的默认占位贴图不要；运行时建的贴图(市民头像等)也在/Engine/Transient下面，那些要。
		const FString path = texture->GetPathName();
		if (path.StartsWith(TEXT("/Engine/")) && !path.StartsWith(TEXT("/Engine/Transient"))) return;
		const FString assetName = texture->GetName();
		const int32 penalty = IsSecondary(paramName) || IsSecondary(assetName) ? 50 : 0;
		if (texture->CompressionSettings == TC_Normalmap) {
			normal.Offer(texture, 100 - penalty);
			return;
		}
		FPackedChannels channels;
		ETextureRole role = paramName.IsEmpty() ? ETextureRole::None : RoleByName(paramName, texture->SRGB, channels);
		int32 score = 100 - penalty;
		if (role == ETextureRole::None) {
			role = RoleByName(assetName, texture->SRGB, channels);
			score -= 10;
		}
		switch (role) {
		case ETextureRole::Color: color.Offer(texture, score); break;
		case ETextureRole::Roughness: roughness.Offer(texture, score); break;
		case ETextureRole::Metallic: metallic.Offer(texture, score); break;
		case ETextureRole::Packed: if (score > packed.score) { packed.Offer(texture, score); packedChannels = channels; } break;
		case ETextureRole::Emissive: emissive.Offer(texture, score); break;
		case ETextureRole::Opacity: opacity.Offer(texture, score); break;
		default: if (texture->SRGB) anyColor.Offer(texture, 100 - penalty); break; // 名字认不出，但是sRGB的：多半是颜色
		}
	};
	TArray<FMaterialParameterInfo> infos;
	TArray<FGuid> ids;
	TSet<UTexture*> seen;
	source->GetAllTextureParameterInfo(infos, ids);
	for (const FMaterialParameterInfo& info : infos) {
		UTexture* texture = nullptr;
		if (!source->GetTextureParameterValue(info, texture) || !texture) continue;
		seen.Add(texture);
		consider(texture, info.Name.ToString());
	}
	TArray<UTexture*> used;
	source->GetUsedTextures(used);
	for (UTexture* texture : used) if (texture && !seen.Contains(texture)) consider(texture, FString());
	if (!color.texture) color = anyColor;

	// ---- 颜色参数 ----
	FLinearColor tint = FLinearColor::White, glow = FLinearColor::White;
	int32 tintScore = -1;
	bool bHasGlowColor = false;
	infos.Reset();
	ids.Reset();
	source->GetAllVectorParameterInfo(infos, ids);
	for (const FMaterialParameterInfo& info : infos) {
		FLinearColor value;
		if (!source->GetVectorParameterValue(info, value)) continue;
		const FString name = info.Name.ToString();
		const int32 score = ScoreColorName(name);
		if (score > tintScore) { tint = value; tintScore = score; }
		if (name.Contains(TEXT("emissi")) || name.Contains(TEXT("glow"))) { glow = value; bHasGlowColor = true; }
	}

	// ---- 数值参数 ----
	TOptional<float> roughnessValue, metallicValue, opacityValue, glowValue, tiling;
	infos.Reset();
	ids.Reset();
	source->GetAllScalarParameterInfo(infos, ids);
	for (const FMaterialParameterInfo& info : infos) {
		float value = 0.f;
		const FString name = info.Name.ToString();
		if (IsSecondary(name) || !source->GetScalarParameterValue(info, value)) continue;
		const FString lower = name.ToLower();
		if (lower.Contains(TEXT("emissi")) || lower.Contains(TEXT("glow"))) glowValue = value;
		else if (lower.Contains(TEXT("gloss")) || lower.Contains(TEXT("smooth"))) roughnessValue = 1.f - value;
		else if (lower.Contains(TEXT("rough"))) roughnessValue = value;
		else if (lower.Contains(TEXT("metal"))) metallicValue = value;
		else if (lower.Contains(TEXT("transparen"))) opacityValue = 1.f - value;
		else if (lower.Contains(TEXT("opacity"))) opacityValue = value;
		else if (lower.Contains(TEXT("tiling")) || lower.Contains(TEXT("uvscale")) || lower.Contains(TEXT("uv scale"))) tiling = value;
	}

	const bool bHasColor = color.texture != nullptr || tintScore >= 0;
	if (color.texture && (tintScore < 0 || tint.GetLuminance() < 0.02f)) tint = FLinearColor::White; // 有贴图又接近全黑：多半是没用上的参数
	if (!bHasColor) {
		tint = bTranslucent ? FLinearColor(0.1f, 0.1f, 0.1f) : FLinearColor(0.35f, 0.35f, 0.35f);
		if (!reportedMaterials.Contains(source->GetPathName())) {
			reportedMaterials.Add(source->GetPathName());
			UE_LOG(LogTemp, Log, TEXT("UStreamFadeMaterials: 材质 %s 认不出颜色，渐变时用默认灰"), *source->GetPathName());
		}
	}

	if (color.texture) fade->SetTextureParameterValue(bUnlit ? TEXT("EmissiveTexture") : TEXT("BaseColorTexture"), color.texture);
	tint.A = 1.f;
	fade->SetVectorParameterValue(bUnlit ? TEXT("Emissive") : TEXT("BaseColor"), tint);
	if (bUnlit) {
		fade->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor::Black);
	}
	else if (emissive.texture || bHasGlowColor) {
		if (emissive.texture) fade->SetTextureParameterValue(TEXT("EmissiveTexture"), emissive.texture);
		fade->SetVectorParameterValue(TEXT("Emissive"), glow * glowValue.Get(1.f));
	}
	if (normal.texture) {
		fade->SetTextureParameterValue(TEXT("NormalTexture"), normal.texture);
		fade->SetScalarParameterValue(TEXT("NormalAmount"), 1.f);
	}

	// 有贴图时贴图×系数(没有系数参数就是1)，没有贴图时直接用数值。
	auto setSurface = [&](const TCHAR* valueName, const TCHAR* textureName, const TCHAR* maskName, UTexture* own, const FLinearColor& packedMask,
		const TOptional<float>& value, float fallback) {
		UTexture* texture = own ? own : packed.texture;
		if (texture) {
			fade->SetTextureParameterValue(textureName, texture);
			fade->SetVectorParameterValue(maskName, own ? FLinearColor::Red : packedMask);
		}
		fade->SetScalarParameterValue(valueName, texture ? (value.IsSet() && *value > 0.f ? *value : 1.f) : value.Get(fallback));
	};
	setSurface(TEXT("Roughness"), TEXT("RoughnessTexture"), TEXT("RoughnessMask"), roughness.texture, packedChannels.roughness, roughnessValue, 0.5f);
	setSurface(TEXT("Metallic"), TEXT("MetallicTexture"), TEXT("MetallicMask"), metallic.texture, packedChannels.metallic, metallicValue, 0.f);
	if (tiling.IsSet() && *tiling > 0.f) fade->SetScalarParameterValue(TEXT("Tiling"), *tiling);

	// 不透明度：有专门的贴图用它，否则半透明/镂空材质用颜色贴图的Alpha(没有Alpha的贴图采样出来是1)。
	if (bTranslucent || bMasked) {
		if (opacity.texture) {
			fade->SetTextureParameterValue(TEXT("OpacityTexture"), opacity.texture);
			fade->SetVectorParameterValue(TEXT("OpacityMaskChannel"), FLinearColor::Red);
		}
		else if (color.texture) {
			fade->SetTextureParameterValue(TEXT("OpacityTexture"), color.texture);
			fade->SetVectorParameterValue(TEXT("OpacityMaskChannel"), FLinearColor(0.f, 0.f, 0.f, 1.f));
		}
		if (bTranslucent) fade->SetScalarParameterValue(TEXT("Opacity"), opacityValue.Get(opacity.texture || color.texture ? 1.f : 0.3f));
		if (bMasked && (opacity.texture || color.texture)) {
			fade->SetScalarParameterValue(TEXT("FadeUseMask"), 1.f);
			fade->SetScalarParameterValue(TEXT("FadeMaskClip"), source->GetOpacityMaskClipValue());
		}
	}
}
