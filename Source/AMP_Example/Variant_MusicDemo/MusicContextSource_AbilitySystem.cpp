// Music demo, PULL style: generic AbilitySystem context source.

#include "MusicContextSource_AbilitySystem.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AdaptiveMusicTags.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "MusicDemoAttributeSet.h"

UMusicContextSource_AbilitySystem::UMusicContextSource_AbilitySystem()
{
	// Default mapping for this project. In another project, replace these with your own attribute set's attributes.
	FMusicAttributeValue HealthPct;
	HealthPct.ValueTag = AdaptiveMusicTags::Music_Value_HealthPct;
	HealthPct.Attribute = UMusicDemoAttributeSet::GetHealthAttribute();
	HealthPct.DivideBy = UMusicDemoAttributeSet::GetMaxHealthAttribute();
	Values.Add(HealthPct);
}

void UMusicContextSource_AbilitySystem::Deinitialize()
{
	UnbindFromAbilitySystem();
	Super::Deinitialize();
}

UAbilitySystemComponent* UMusicContextSource_AbilitySystem::FindAbilitySystem(const APlayerController* PlayerController) const
{
	if (!PlayerController)
	{
		return nullptr;
	}

	if (UAbilitySystemComponent* PawnASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PlayerController->GetPawn()))
	{
		return PawnASC;
	}

	return UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PlayerController->PlayerState);
}

void UMusicContextSource_AbilitySystem::BindToAbilitySystem(UAbilitySystemComponent* ASC)
{
	if (BoundASC.Get() == ASC)
	{
		return;
	}

	UnbindFromAbilitySystem();

	if (ASC)
	{
		// Any tag count change on the ASC (loose, effect-granted or ability-granted) dirties the music context.
		TagChangedHandle = ASC->RegisterGenericGameplayTagEvent().AddUObject(this, &UMusicContextSource_AbilitySystem::OnTagChanged);
		BoundASC = ASC;
	}
}

void UMusicContextSource_AbilitySystem::UnbindFromAbilitySystem()
{
	if (UAbilitySystemComponent* OldASC = BoundASC.Get())
	{
		OldASC->RegisterGenericGameplayTagEvent().Remove(TagChangedHandle);
	}
	TagChangedHandle.Reset();
	BoundASC.Reset();
}

void UMusicContextSource_AbilitySystem::OnTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	MarkContextDirty();
}

void UMusicContextSource_AbilitySystem::GatherPlayerContext_Implementation(APlayerController* PlayerController, FAdaptiveMusicContextBuilder& Builder)
{
	UAbilitySystemComponent* ASC = FindAbilitySystem(PlayerController);

	// Rebinding here (not just once in Initialize) follows the player across respawns: each new pawn has a new ASC.
	BindToAbilitySystem(ASC);

	if (!ASC)
	{
		return;
	}

	const FGameplayTagContainer& Owned = ASC->GetOwnedGameplayTags();
	if (TagFilter.IsEmpty())
	{
		Builder.AddTags(Owned);
	}
	else
	{
		Builder.AddTags(Owned.Filter(TagFilter));
	}
}

void UMusicContextSource_AbilitySystem::GatherPlayerValues_Implementation(APlayerController* PlayerController, FAdaptiveMusicContextBuilder& Builder)
{
	const UAbilitySystemComponent* ASC = FindAbilitySystem(PlayerController);
	if (!ASC)
	{
		return;
	}

	for (const FMusicAttributeValue& Entry : Values)
	{
		if (!Entry.ValueTag.IsValid() || !Entry.Attribute.IsValid() || !ASC->HasAttributeSetForAttribute(Entry.Attribute))
		{
			continue;
		}

		float Amount = ASC->GetNumericAttribute(Entry.Attribute);
		if (Entry.DivideBy.IsValid() && ASC->HasAttributeSetForAttribute(Entry.DivideBy))
		{
			const float Divisor = ASC->GetNumericAttribute(Entry.DivideBy);
			Amount = FMath::IsNearlyZero(Divisor) ? 0.f : Amount / Divisor;
		}
		Builder.SetValue(Entry.ValueTag, Amount);
	}
}
