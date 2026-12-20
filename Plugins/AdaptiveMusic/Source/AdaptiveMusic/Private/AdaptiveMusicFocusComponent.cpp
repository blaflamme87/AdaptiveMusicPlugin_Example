// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicFocusComponent.h"

#include "AdaptiveMusicSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicFocusComponent)

UAdaptiveMusicFocusComponent::UAdaptiveMusicFocusComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UAdaptiveMusicFocusComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ThisClass, EngagedPlayers);
	DOREPLIFETIME(ThisClass, bEngageEveryone);
	DOREPLIFETIME(ThisClass, FocusTags);
	DOREPLIFETIME(ThisClass, Values);
}

bool UAdaptiveMusicFocusComponent::HasAuthorityOnOwner() const
{
	const AActor* Owner = GetOwner();
	return Owner && Owner->HasAuthority();
}

void UAdaptiveMusicFocusComponent::BeginPlay()
{
	Super::BeginPlay();

	// Clients (and listen servers) register with the music subsystem; dedicated servers have none.
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UWorld* World = GetWorld())
		{
			if (UAdaptiveMusicSubsystem* MusicSubsystem = World->GetSubsystem<UAdaptiveMusicSubsystem>())
			{
				MusicSubsystem->RegisterFocusComponent(this);
			}
		}
	}
}

void UAdaptiveMusicFocusComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UWorld* World = GetWorld())
		{
			if (UAdaptiveMusicSubsystem* MusicSubsystem = World->GetSubsystem<UAdaptiveMusicSubsystem>())
			{
				MusicSubsystem->UnregisterFocusComponent(this);
			}
		}
	}

	Super::EndPlay(EndPlayReason);
}

void UAdaptiveMusicFocusComponent::SetEngaged(APlayerState* Player, bool bEngaged)
{
	if (!HasAuthorityOnOwner() || !Player)
	{
		return;
	}

	if (bEngaged)
	{
		EngagedPlayers.AddUnique(Player);
	}
	else
	{
		EngagedPlayers.Remove(Player);
	}
}

void UAdaptiveMusicFocusComponent::SetEngageEveryone(bool bInEngageEveryone)
{
	if (HasAuthorityOnOwner())
	{
		bEngageEveryone = bInEngageEveryone;
	}
}

void UAdaptiveMusicFocusComponent::AddFocusTag(FGameplayTag Tag)
{
	if (HasAuthorityOnOwner() && Tag.IsValid() && !FocusTags.HasTagExact(Tag))
	{
		FocusTags.AddTag(Tag);
	}
}

void UAdaptiveMusicFocusComponent::RemoveFocusTag(FGameplayTag Tag)
{
	if (HasAuthorityOnOwner() && FocusTags.HasTagExact(Tag))
	{
		FocusTags.RemoveTag(Tag);
	}
}

void UAdaptiveMusicFocusComponent::RemoveFocusTagsMatching(FGameplayTag Parent)
{
	if (!HasAuthorityOnOwner() || !Parent.IsValid())
	{
		return;
	}

	FGameplayTagContainer ToRemove;
	for (const FGameplayTag& Tag : FocusTags)
	{
		if (Tag.MatchesTag(Parent))
		{
			ToRemove.AddTagFast(Tag);
		}
	}

	if (!ToRemove.IsEmpty())
	{
		FocusTags.RemoveTags(ToRemove);
	}
}

void UAdaptiveMusicFocusComponent::SetFocusTags(const FGameplayTagContainer& Tags)
{
	if (HasAuthorityOnOwner() && FocusTags != Tags)
	{
		FocusTags = Tags;
	}
}

void UAdaptiveMusicFocusComponent::SetValue(FGameplayTag ValueTag, float Amount)
{
	if (!HasAuthorityOnOwner() || !ValueTag.IsValid())
	{
		return;
	}

	for (FAdaptiveMusicFocusValue& Existing : Values)
	{
		if (Existing.Value == ValueTag)
		{
			// Skip tiny changes so a draining health bar doesn't replicate every hit.
			if (!FMath::IsNearlyEqual(Existing.Amount, Amount, 0.001f))
			{
				Existing.Amount = Amount;
			}
			return;
		}
	}

	FAdaptiveMusicFocusValue& NewValue = Values.AddDefaulted_GetRef();
	NewValue.Value = ValueTag;
	NewValue.Amount = Amount;
}

bool UAdaptiveMusicFocusComponent::IsEngagedWith(const APlayerState* Player) const
{
	return bEngageEveryone || (Player && EngagedPlayers.Contains(Player));
}

bool UAdaptiveMusicFocusComponent::HasFocusTag(FGameplayTag Tag) const
{
	return FocusTags.HasTag(Tag);
}

bool UAdaptiveMusicFocusComponent::GetValue(FGameplayTag ValueTag, float& OutAmount) const
{
	for (const FAdaptiveMusicFocusValue& Existing : Values)
	{
		if (Existing.Value == ValueTag)
		{
			OutAmount = Existing.Amount;
			return true;
		}
	}
	return false;
}
