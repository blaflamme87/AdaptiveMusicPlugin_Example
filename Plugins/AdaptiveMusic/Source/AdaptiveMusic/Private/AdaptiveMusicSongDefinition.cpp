// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicSongDefinition.h"

#include "AdaptiveMusicSettings.h"
#include "HarmonixMidi/MidiFile.h"
#include "Misc/DataValidation.h"
#include "Misc/SecureHash.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicSongDefinition)

float FAdaptiveMusicStinger::GetLengthSeconds() const
{
	if (TempoMap)
	{
		if (const FSongMaps* Maps = TempoMap->GetSongMaps())
		{
			const float LengthMs = Maps->GetSongLengthMs();
			if (LengthMs > 0.0f)
			{
				return LengthMs / 1000.0f;
			}
		}
	}
	if (Sound)
	{
		const float Duration = Sound->GetDuration();
		// Looping or procedural sounds report a huge duration: treat as unknown.
		if (Duration > 0.0f && Duration < 600.0f)
		{
			return Duration;
		}
	}
	return 0.0f;
}

#define LOCTEXT_NAMESPACE "AdaptiveMusic"

int32 UAdaptiveMusicSongDefinition::GetNumStems() const
{
	int32 Count = 0;
	for (const FAdaptiveMusicLayer& Layer : Layers)
	{
		Count += Layer.Variants.Num();
	}
	return Count;
}

int32 UAdaptiveMusicSongDefinition::GetFlatIndex(int32 LayerIndex, int32 VariantIndex) const
{
	if (!Layers.IsValidIndex(LayerIndex) || !Layers[LayerIndex].Variants.IsValidIndex(VariantIndex))
	{
		return INDEX_NONE;
	}

	int32 Index = 0;
	for (int32 i = 0; i < LayerIndex; ++i)
	{
		Index += Layers[i].Variants.Num();
	}
	return Index + VariantIndex;
}

int32 UAdaptiveMusicSongDefinition::FindLayerIndex(FGameplayTag LayerTag) const
{
	if (!LayerTag.IsValid())
	{
		return INDEX_NONE;
	}
	return Layers.IndexOfByPredicate([LayerTag](const FAdaptiveMusicLayer& Layer) { return Layer.LayerTag == LayerTag; });
}

int32 UAdaptiveMusicSongDefinition::FindVariantIndex(int32 LayerIndex, FGameplayTag VariantTag) const
{
	if (!Layers.IsValidIndex(LayerIndex) || !VariantTag.IsValid())
	{
		return INDEX_NONE;
	}
	return Layers[LayerIndex].Variants.IndexOfByPredicate([VariantTag](const FAdaptiveMusicLayerVariant& Variant) { return Variant.VariantTag == VariantTag; });
}

const FAdaptiveMusicSection* UAdaptiveMusicSongDefinition::FindSection(FGameplayTag SectionTag) const
{
	if (!SectionTag.IsValid())
	{
		return nullptr;
	}
	return Sections.FindByPredicate([SectionTag](const FAdaptiveMusicSection& Section) { return Section.SectionTag == SectionTag; });
}

const FAdaptiveMusicSection* UAdaptiveMusicSongDefinition::BarToSection(int32 Bar) const
{
	return Sections.FindByPredicate([Bar](const FAdaptiveMusicSection& Section)
	{
		return Bar >= Section.StartBar && Bar < Section.StartBar + Section.LengthBars;
	});
}

FString UAdaptiveMusicSongDefinition::ComputeStemHash() const
{
	FString Source;
	for (const FAdaptiveMusicLayer& Layer : Layers)
	{
		Source += FString::Printf(TEXT("L:%s;"), *Layer.LayerTag.ToString());
		for (const FAdaptiveMusicLayerVariant& Variant : Layer.Variants)
		{
			Source += FString::Printf(TEXT("V:%s=%s;"), *Variant.VariantTag.ToString(), *GetPathNameSafe(Variant.Wave));
		}
	}
	Source += FString::Printf(TEXT("T:%s;B:%.3f/%d/%d;"), *GetPathNameSafe(TempoMap), Bpm, BeatsPerBar, BeatType);
	return FMD5::HashAnsiString(*Source);
}

#if WITH_EDITOR
EDataValidationResult UAdaptiveMusicSongDefinition::IsDataValid(FDataValidationContext& Context) const
{
	Super::IsDataValid(Context);

	auto Error = [&Context](const FString& Message) { Context.AddError(FText::FromString(Message)); };
	auto Warning = [&Context](const FString& Message) { Context.AddWarning(FText::FromString(Message)); };

	if (!SongTag.IsValid())
	{
		Error(TEXT("SongTag is not set."));
	}
	if (Layers.IsEmpty())
	{
		Error(TEXT("The song has no layers."));
	}

	// Layers, variants, stems.
	TSet<FGameplayTag> SeenLayers;
	const USoundWave* ReferenceWave = nullptr;
	for (int32 LayerIndex = 0; LayerIndex < Layers.Num(); ++LayerIndex)
	{
		const FAdaptiveMusicLayer& Layer = Layers[LayerIndex];
		if (!Layer.LayerTag.IsValid())
		{
			Error(FString::Printf(TEXT("Layer %d has no LayerTag."), LayerIndex));
		}
		else if (SeenLayers.Contains(Layer.LayerTag))
		{
			Error(FString::Printf(TEXT("Duplicate LayerTag %s."), *Layer.LayerTag.ToString()));
		}
		SeenLayers.Add(Layer.LayerTag);

		if (Layer.Variants.IsEmpty())
		{
			Error(FString::Printf(TEXT("Layer %s has no variants."), *Layer.LayerTag.ToString()));
		}
		if (Layer.DefaultVariant.IsValid() && FindVariantIndex(LayerIndex, Layer.DefaultVariant) == INDEX_NONE)
		{
			Error(FString::Printf(TEXT("Layer %s: DefaultVariant %s is not one of its variants."), *Layer.LayerTag.ToString(), *Layer.DefaultVariant.ToString()));
		}

		TSet<FGameplayTag> SeenVariants;
		for (int32 VariantIndex = 0; VariantIndex < Layer.Variants.Num(); ++VariantIndex)
		{
			const FAdaptiveMusicLayerVariant& Variant = Layer.Variants[VariantIndex];
			if (!Variant.VariantTag.IsValid())
			{
				Error(FString::Printf(TEXT("Layer %s variant %d has no VariantTag."), *Layer.LayerTag.ToString(), VariantIndex));
			}
			else if (SeenVariants.Contains(Variant.VariantTag))
			{
				Error(FString::Printf(TEXT("Layer %s: duplicate VariantTag %s."), *Layer.LayerTag.ToString(), *Variant.VariantTag.ToString()));
			}
			SeenVariants.Add(Variant.VariantTag);

			// Suppression: only layers of this song, never the variant's own layer.
			for (const FGameplayTag& Suppressed : Variant.SuppressLayers)
			{
				if (Suppressed == Layer.LayerTag)
				{
					Error(FString::Printf(TEXT("Layer %s variant %s suppresses its own layer."), *Layer.LayerTag.ToString(), *Variant.VariantTag.ToString()));
				}
				else if (FindLayerIndex(Suppressed) == INDEX_NONE)
				{
					Error(FString::Printf(TEXT("Layer %s variant %s suppresses %s, which is not a layer of this song."), *Layer.LayerTag.ToString(), *Variant.VariantTag.ToString(), *Suppressed.ToString()));
				}
			}

			// Stems must match in duration and sample rate.
			if (!Variant.Wave)
			{
				Warning(FString::Printf(TEXT("Layer %s variant %s has no Wave yet; it plays silence."), *Layer.LayerTag.ToString(), *Variant.VariantTag.ToString()));
			}
			else if (!ReferenceWave)
			{
				ReferenceWave = Variant.Wave;
			}
			else
			{
				if (FMath::Abs(Variant.Wave->GetDuration() - ReferenceWave->GetDuration()) > 0.001f)
				{
					Error(FString::Printf(TEXT("%s is %.3f s but %s is %.3f s (stems must match within 1 ms)."),
						*Variant.Wave->GetName(), Variant.Wave->GetDuration(), *ReferenceWave->GetName(), ReferenceWave->GetDuration()));
				}
				if (!FMath::IsNearlyEqual(Variant.Wave->GetSampleRateForCurrentPlatform(), ReferenceWave->GetSampleRateForCurrentPlatform()))
				{
					Error(FString::Printf(TEXT("%s has sample rate %.0f but %s has %.0f."),
						*Variant.Wave->GetName(), Variant.Wave->GetSampleRateForCurrentPlatform(), *ReferenceWave->GetName(), ReferenceWave->GetSampleRateForCurrentPlatform()));
				}
			}
		}
	}

	const int32 StemBudget = UAdaptiveMusicSettings::Get()->StemWarningThreshold;
	if (GetNumStems() > StemBudget)
	{
		Warning(FString::Printf(TEXT("The song has %d stems; more than %d may cost too much CPU (every stem decodes continuously)."), GetNumStems(), StemBudget));
	}

	// Sections: unique, sane, inside the song, no overlap.
	// The "inside the song" check needs a constant bar length, so it only runs without a tempo map.
	float SongBars = 0.0f;
	if (!TempoMap && ReferenceWave && Bpm > 0.0f && BeatsPerBar > 0 && BeatType > 0)
	{
		const float SecondsPerBar = (60.0f / Bpm) * BeatsPerBar * (4.0f / BeatType);
		SongBars = ReferenceWave->GetDuration() / SecondsPerBar;
	}

	TSet<FGameplayTag> SeenSections;
	for (int32 i = 0; i < Sections.Num(); ++i)
	{
		const FAdaptiveMusicSection& Section = Sections[i];
		if (!Section.SectionTag.IsValid())
		{
			Error(FString::Printf(TEXT("Section %d has no SectionTag."), i));
		}
		else if (SeenSections.Contains(Section.SectionTag))
		{
			Error(FString::Printf(TEXT("Duplicate SectionTag %s."), *Section.SectionTag.ToString()));
		}
		SeenSections.Add(Section.SectionTag);

		if (Section.StartBar < 1 || Section.LengthBars < 1)
		{
			Error(FString::Printf(TEXT("Section %s needs StartBar >= 1 and LengthBars >= 1."), *Section.SectionTag.ToString()));
		}
		if (SongBars > 0.0f && Section.StartBar + Section.LengthBars - 1 > SongBars + 0.01f)
		{
			Error(FString::Printf(TEXT("Section %s ends at bar %d but the song is only %.2f bars long."), *Section.SectionTag.ToString(), Section.StartBar + Section.LengthBars - 1, SongBars));
		}
		if (Section.NextSection.IsValid() && !SeenSections.Contains(Section.NextSection) && !Sections.ContainsByPredicate([&Section](const FAdaptiveMusicSection& Other) { return Other.SectionTag == Section.NextSection; }))
		{
			Error(FString::Printf(TEXT("Section %s: NextSection %s does not exist."), *Section.SectionTag.ToString(), *Section.NextSection.ToString()));
		}
		for (int32 j = i + 1; j < Sections.Num(); ++j)
		{
			const FAdaptiveMusicSection& Other = Sections[j];
			if (Section.StartBar < Other.StartBar + Other.LengthBars && Other.StartBar < Section.StartBar + Section.LengthBars)
			{
				Error(FString::Printf(TEXT("Sections %s and %s overlap."), *Section.SectionTag.ToString(), *Other.SectionTag.ToString()));
			}
		}
	}
	if (StartSection.IsValid() && !FindSection(StartSection))
	{
		Error(FString::Printf(TEXT("StartSection %s is not one of the song's sections."), *StartSection.ToString()));
	}

	// Generated MetaSound must exist and match the current stem list (FString != is case-insensitive).
	if (GeneratedMetaSound.IsNull())
	{
		Warning(TEXT("MetaSound missing: right-click > Generate Music MetaSound."));
	}
	else if (GeneratedStemHash != ComputeStemHash())
	{
		Warning(TEXT("MetaSound out of date: right-click > Generate Music MetaSound."));
	}

	return ((Context.GetNumErrors() > 0) ? EDataValidationResult::Invalid : EDataValidationResult::Valid);
}
#endif // WITH_EDITOR

#undef LOCTEXT_NAMESPACE
