// Music demo: native instant damage GameplayEffect.

#include "MusicDemoGE_Damage.h"

#include "MusicDemoAttributeSet.h"
#include "MusicDemoTags.h"

UMusicDemoGE_Damage::UMusicDemoGE_Damage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FSetByCallerFloat SetByCaller;
	SetByCaller.DataTag = MusicDemoTags::Data_Damage;

	FGameplayModifierInfo HealthMod;
	HealthMod.Attribute = UMusicDemoAttributeSet::GetHealthAttribute();
	HealthMod.ModifierOp = EGameplayModOp::Additive;
	HealthMod.ModifierMagnitude = FGameplayEffectModifierMagnitude(SetByCaller);

	Modifiers.Add(HealthMod);
}
