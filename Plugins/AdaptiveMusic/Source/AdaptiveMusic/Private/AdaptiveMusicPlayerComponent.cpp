// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicPlayerComponent.h"

#include "AdaptiveMusicSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicPlayerComponent)

UAdaptiveMusicPlayerComponent::UAdaptiveMusicPlayerComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UAdaptiveMusicPlayerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(ThisClass, ReplicatedTags, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ThisClass, ReplicatedValues, COND_OwnerOnly);
}

bool UAdaptiveMusicPlayerComponent::IsLocalOwner() const
{
	const AActor* Owner = GetOwner();
	if (const APlayerController* PlayerController = Cast<APlayerController>(Owner))
	{
		return PlayerController->IsLocalController();
	}
	return Owner && Owner->HasLocalNetOwner();
}

bool UAdaptiveMusicPlayerComponent::HasAuthorityOnOwner() const
{
	const AActor* Owner = GetOwner();
	return Owner && Owner->HasAuthority();
}

void UAdaptiveMusicPlayerComponent::BeginPlay()
{
	Super::BeginPlay();

	// Dedicated servers have no music subsystem.
	if (GetNetMode() != NM_DedicatedServer && IsLocalOwner())
	{
		if (UWorld* World = GetWorld())
		{
			if (UAdaptiveMusicSubsystem* MusicSubsystem = World->GetSubsystem<UAdaptiveMusicSubsystem>())
			{
				MusicSubsystem->RegisterPlayerComponent(this);
				bRegistered = true;
			}
		}
	}
}

void UAdaptiveMusicPlayerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bRegistered)
	{
		if (UWorld* World = GetWorld())
		{
			if (UAdaptiveMusicSubsystem* MusicSubsystem = World->GetSubsystem<UAdaptiveMusicSubsystem>())
			{
				MusicSubsystem->UnregisterPlayerComponent(this);
			}
		}
		bRegistered = false;
	}

	Super::EndPlay(EndPlayReason);
}

void UAdaptiveMusicPlayerComponent::NotifyChanged()
{
	if (bRegistered)
	{
		if (UWorld* World = GetWorld())
		{
			if (UAdaptiveMusicSubsystem* MusicSubsystem = World->GetSubsystem<UAdaptiveMusicSubsystem>())
			{
				MusicSubsystem->MarkContextDirty();
			}
		}
	}
}

void UAdaptiveMusicPlayerComponent::AddMusicTag(FGameplayTag Tag)
{
	if (!Tag.IsValid())
	{
		return;
	}

	if (IsLocalOwner())
	{
		++LocalTagCounts.FindOrAdd(Tag);
		NotifyChanged();
	}
	else if (HasAuthorityOnOwner())
	{
		++ServerTagCounts.FindOrAdd(Tag);
		RebuildReplicatedTags();
	}
	else
	{
		UE_LOG(LogAdaptiveMusic, Warning, TEXT("AddMusicTag(%s) ignored: %s is neither the local player's nor server-owned."), *Tag.ToString(), *GetNameSafe(GetOwner()));
	}
}

void UAdaptiveMusicPlayerComponent::RemoveMusicTag(FGameplayTag Tag)
{
	if (IsLocalOwner())
	{
		if (int32* Count = LocalTagCounts.Find(Tag))
		{
			if (--(*Count) <= 0)
			{
				LocalTagCounts.Remove(Tag);
			}
			NotifyChanged();
		}
	}
	else if (HasAuthorityOnOwner())
	{
		if (int32* Count = ServerTagCounts.Find(Tag))
		{
			if (--(*Count) <= 0)
			{
				ServerTagCounts.Remove(Tag);
			}
			RebuildReplicatedTags();
		}
	}
	else
	{
		UE_LOG(LogAdaptiveMusic, Warning, TEXT("RemoveMusicTag(%s) ignored: %s is neither the local player's nor server-owned."), *Tag.ToString(), *GetNameSafe(GetOwner()));
	}
}

void UAdaptiveMusicPlayerComponent::AddMusicTags(const FGameplayTagContainer& Tags)
{
	for (const FGameplayTag& Tag : Tags)
	{
		AddMusicTag(Tag);
	}
}

void UAdaptiveMusicPlayerComponent::RemoveMusicTags(const FGameplayTagContainer& Tags)
{
	for (const FGameplayTag& Tag : Tags)
	{
		RemoveMusicTag(Tag);
	}
}

bool UAdaptiveMusicPlayerComponent::HasMusicTag(FGameplayTag Tag) const
{
	if (LocalTagCounts.Contains(Tag) || ServerTagCounts.Contains(Tag))
	{
		return true;
	}
	return ReplicatedTags.ContainsByPredicate([&Tag](const FAdaptiveMusicReplicatedTag& Entry) { return Entry.Tag == Tag && Entry.Count > 0; });
}

void UAdaptiveMusicPlayerComponent::SetMusicValue(FGameplayTag ValueTag, float Amount)
{
	if (!ValueTag.IsValid())
	{
		return;
	}

	if (IsLocalOwner())
	{
		LocalValues.Add(ValueTag, Amount);
		NotifyChanged();
	}
	else if (HasAuthorityOnOwner())
	{
		ServerValues.Add(ValueTag, Amount);
		RebuildReplicatedValues();
	}
	else
	{
		UE_LOG(LogAdaptiveMusic, Warning, TEXT("SetMusicValue(%s) ignored: %s is neither the local player's nor server-owned."), *ValueTag.ToString(), *GetNameSafe(GetOwner()));
	}
}

void UAdaptiveMusicPlayerComponent::ClearMusicValue(FGameplayTag ValueTag)
{
	if (IsLocalOwner())
	{
		if (LocalValues.Remove(ValueTag) > 0)
		{
			NotifyChanged();
		}
	}
	else if (HasAuthorityOnOwner())
	{
		if (ServerValues.Remove(ValueTag) > 0)
		{
			RebuildReplicatedValues();
		}
	}
}

void UAdaptiveMusicPlayerComponent::RebuildReplicatedTags()
{
	ReplicatedTags.Reset();
	for (const TPair<FGameplayTag, int32>& Pair : ServerTagCounts)
	{
		FAdaptiveMusicReplicatedTag& Entry = ReplicatedTags.AddDefaulted_GetRef();
		Entry.Tag = Pair.Key;
		Entry.Count = Pair.Value;
	}
}

void UAdaptiveMusicPlayerComponent::RebuildReplicatedValues()
{
	ReplicatedValues.Reset();
	for (const TPair<FGameplayTag, float>& Pair : ServerValues)
	{
		FAdaptiveMusicReplicatedValue& Entry = ReplicatedValues.AddDefaulted_GetRef();
		Entry.Tag = Pair.Key;
		Entry.Value = Pair.Value;
	}
}

void UAdaptiveMusicPlayerComponent::OnRep_ReplicatedTags()
{
	NotifyChanged();
}

void UAdaptiveMusicPlayerComponent::OnRep_ReplicatedValues()
{
	NotifyChanged();
}

void UAdaptiveMusicPlayerComponent::AppendTags(FGameplayTagContainer& OutTags) const
{
	for (const TPair<FGameplayTag, int32>& Pair : LocalTagCounts)
	{
		OutTags.AddTag(Pair.Key);
	}
	for (const FAdaptiveMusicReplicatedTag& Entry : ReplicatedTags)
	{
		if (Entry.Count > 0 && Entry.Tag.IsValid())
		{
			OutTags.AddTag(Entry.Tag);
		}
	}
}

void UAdaptiveMusicPlayerComponent::AppendValues(TMap<FGameplayTag, float>& OutValues) const
{
	for (const FAdaptiveMusicReplicatedValue& Entry : ReplicatedValues)
	{
		OutValues.Add(Entry.Tag, Entry.Value);
	}
	for (const TPair<FGameplayTag, float>& Pair : LocalValues)
	{
		OutValues.Add(Pair.Key, Pair.Value);
	}
}
