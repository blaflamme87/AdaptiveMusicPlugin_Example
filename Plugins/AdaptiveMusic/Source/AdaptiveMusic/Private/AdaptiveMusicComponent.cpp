// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AdaptiveMusicSettings.h"
#include "AdaptiveMusicSongDefinition.h"
#include "AdaptiveMusicSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameplayTagAssetInterface.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicComponent)

namespace AdaptiveMusicComponentPrivate
{
	constexpr int32 MaxEntries = 32;

	/** Walks the owner chain to the player it belongs to. Stops at an AI controller or an AI pawn (not a player's thing). */
	static void ResolveOwningPlayer(const AActor* Start, APlayerController*& OutController, APlayerState*& OutPlayerState)
	{
		OutController = nullptr;
		OutPlayerState = nullptr;
		for (const AActor* Actor = Start; Actor; Actor = Actor->GetOwner())
		{
			if (const APlayerState* PlayerState = Cast<APlayerState>(Actor))
			{
				OutPlayerState = const_cast<APlayerState*>(PlayerState);
				OutController = PlayerState->GetPlayerController();
				return;
			}
			if (const APlayerController* Controller = Cast<APlayerController>(Actor))
			{
				OutController = const_cast<APlayerController*>(Controller);
				OutPlayerState = Controller->PlayerState;
				return;
			}
			if (Cast<AController>(Actor))
			{
				return; // an AI controller: not a player's thing
			}
			if (const APawn* Pawn = Cast<APawn>(Actor))
			{
				if (Pawn->IsPlayerControlled())
				{
					OutPlayerState = Pawn->GetPlayerState();
					OutController = Cast<APlayerController>(Pawn->GetController());
				}
				return;
			}
		}
	}

	static APlayerState* ToPlayerState(AActor* Actor)
	{
		if (APlayerState* PlayerState = Cast<APlayerState>(Actor))
		{
			return PlayerState;
		}
		if (const APawn* Pawn = Cast<APawn>(Actor))
		{
			return Pawn->GetPlayerState();
		}
		if (const AController* Controller = Cast<AController>(Actor))
		{
			return Controller->PlayerState;
		}
		return nullptr;
	}

	static bool Compare(float Value, EAdaptiveMusicCompare Compare, float Threshold)
	{
		switch (Compare)
		{
		case EAdaptiveMusicCompare::Less:           return Value < Threshold;
		case EAdaptiveMusicCompare::LessOrEqual:    return Value <= Threshold;
		case EAdaptiveMusicCompare::Greater:        return Value > Threshold;
		case EAdaptiveMusicCompare::GreaterOrEqual: return Value >= Threshold;
		}
		return false;
	}
}

bool FAdaptiveMusicEntry::AppliesInSong(const UAdaptiveMusicSongDefinition* InSong) const
{
	return OnlyInSongs.IsEmpty() || (InSong && OnlyInSongs.Contains(InSong));
}

UAdaptiveMusicComponent::UAdaptiveMusicComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Ticks every CheckInterval to re-check the owner's tags and attributes (only where the entries are evaluated).
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(true);
}

void UAdaptiveMusicComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, Targets);
	DOREPLIFETIME(ThisClass, PushedTags);
	DOREPLIFETIME(ThisClass, bManualActive);
	DOREPLIFETIME(ThisClass, ActiveEntryBits);
}

void UAdaptiveMusicComponent::BeginPlay()
{
	Super::BeginPlay();

	if (Entries.Num() > AdaptiveMusicComponentPrivate::MaxEntries)
	{
		UE_LOG(LogAdaptiveMusic, Warning, TEXT("%s on %s has %d entries; only the first %d are used."), *GetName(),
			*GetNameSafe(GetOwner()), Entries.Num(), AdaptiveMusicComponentPrivate::MaxEntries);
	}
	EntryActiveSince.Init(0.0, Entries.Num());
	SetComponentTickInterval(FMath::Max(0.0f, CheckInterval));

	// Music is client side; dedicated servers have no music subsystem (Get returns null there) but still evaluate
	// server-side components for the clients.
	if (UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this))
	{
		bRegistered = true;
		Music->RegisterMusicComponent(this);
	}
	if (ShouldEvaluateHere())
	{
		RefreshMusic();
	}
}

void UAdaptiveMusicComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bRegistered)
	{
		if (UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this))
		{
			Music->UnregisterMusicComponent(this);
		}
		bRegistered = false;
	}
	Super::EndPlay(EndPlayReason);
}

void UAdaptiveMusicComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (ShouldEvaluateHere())
	{
		RefreshMusic();
	}
}

// ---------------------------------------------------------------------------------------------------------
// Who it's for
// ---------------------------------------------------------------------------------------------------------

APlayerState* UAdaptiveMusicComponent::GetOwningPlayer() const
{
	APlayerController* Controller = nullptr;
	APlayerState* PlayerState = nullptr;
	AdaptiveMusicComponentPrivate::ResolveOwningPlayer(GetOwner(), Controller, PlayerState);
	return PlayerState;
}

bool UAdaptiveMusicComponent::IsForPlayer(const APlayerController* PlayerController) const
{
	if (!PlayerController)
	{
		return false;
	}
	APlayerController* OwnController = nullptr;
	APlayerState* OwnPlayerState = nullptr;
	AdaptiveMusicComponentPrivate::ResolveOwningPlayer(GetOwner(), OwnController, OwnPlayerState);
	if ((OwnController && OwnController == PlayerController) || (OwnPlayerState && OwnPlayerState == PlayerController->PlayerState))
	{
		return true;
	}
	return PlayerController->PlayerState && Targets.Contains(PlayerController->PlayerState);
}

bool UAdaptiveMusicComponent::ShouldEvaluateHere() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}
	APlayerController* OwnController = nullptr;
	APlayerState* OwnPlayerState = nullptr;
	AdaptiveMusicComponentPrivate::ResolveOwningPlayer(Owner, OwnController, OwnPlayerState);
	if (OwnController || OwnPlayerState)
	{
		// A player's own thing: evaluated on that player's machine.
		return OwnController && OwnController->IsLocalController();
	}
	// Enemies and world actors: the server decides, the result replicates.
	return Owner->HasAuthority();
}

void UAdaptiveMusicComponent::AddMusicTarget(AActor* Player)
{
	APlayerState* PlayerState = AdaptiveMusicComponentPrivate::ToPlayerState(Player);
	if (!PlayerState)
	{
		if (Player)
		{
			UE_LOG(LogAdaptiveMusic, Warning, TEXT("%s on %s: Add Music Target got %s, which has no player state yet."),
				*GetName(), *GetNameSafe(GetOwner()), *GetNameSafe(Player));
		}
		return;
	}
	if (!Targets.Contains(PlayerState))
	{
		Targets.Add(PlayerState);
		NotifyChanged();
	}
}

void UAdaptiveMusicComponent::RemoveMusicTarget(AActor* Player)
{
	APlayerState* PlayerState = AdaptiveMusicComponentPrivate::ToPlayerState(Player);
	if (PlayerState && Targets.Remove(PlayerState) > 0)
	{
		NotifyChanged();
	}
}

void UAdaptiveMusicComponent::ClearMusicTargets()
{
	if (!Targets.IsEmpty())
	{
		Targets.Reset();
		NotifyChanged();
	}
}

TArray<APlayerState*> UAdaptiveMusicComponent::GetMusicTargets() const
{
	TArray<APlayerState*> Result;
	for (const TObjectPtr<APlayerState>& Target : Targets)
	{
		if (Target)
		{
			Result.Add(Target);
		}
	}
	return Result;
}

void UAdaptiveMusicComponent::OnRep_Targets()
{
	NotifyChanged();
}

// ---------------------------------------------------------------------------------------------------------
// Tags and attributes
// ---------------------------------------------------------------------------------------------------------

FGameplayTagContainer UAdaptiveMusicComponent::GatherActorTags(const AActor* Actor)
{
	FGameplayTagContainer Result;
	auto AddFrom = [&Result](const AActor* Source)
	{
		if (!Source)
		{
			return;
		}
		if (const IGameplayTagAssetInterface* TagActor = Cast<IGameplayTagAssetInterface>(Source))
		{
			FGameplayTagContainer Tags;
			TagActor->GetOwnedGameplayTags(Tags);
			Result.AppendTags(Tags);
		}
		// Ability system components (and any other tag-owning component).
		for (const UActorComponent* Component : Source->GetComponents())
		{
			if (const IGameplayTagAssetInterface* TagComponent = Cast<IGameplayTagAssetInterface>(Component))
			{
				FGameplayTagContainer Tags;
				TagComponent->GetOwnedGameplayTags(Tags);
				Result.AppendTags(Tags);
			}
		}
	};

	AddFrom(Actor);
	if (const APawn* Pawn = Cast<APawn>(Actor))
	{
		// Players often keep their ability system on the player state.
		AddFrom(Pawn->GetPlayerState());
	}
	else if (const AController* Controller = Cast<AController>(Actor))
	{
		AddFrom(Controller->GetPawn());
		AddFrom(Controller->PlayerState);
	}
	return Result;
}

FGameplayTagContainer UAdaptiveMusicComponent::GetOwnerTags() const
{
	FGameplayTagContainer Result = GatherActorTags(GetOwner());
	for (const FAdaptiveMusicPushedTag& Pushed : PushedTags)
	{
		if (Pushed.Count > 0)
		{
			Result.AddTag(Pushed.Tag);
		}
	}
	return Result;
}

void UAdaptiveMusicComponent::AddMusicTag(FGameplayTag Tag)
{
	if (!Tag.IsValid())
	{
		return;
	}
	FAdaptiveMusicPushedTag* Found = PushedTags.FindByPredicate([&Tag](const FAdaptiveMusicPushedTag& Pushed) { return Pushed.Tag == Tag; });
	if (Found)
	{
		++Found->Count;
	}
	else
	{
		PushedTags.Add({ Tag, 1 });
	}
	NotifyChanged();
}

void UAdaptiveMusicComponent::RemoveMusicTag(FGameplayTag Tag)
{
	const int32 Index = PushedTags.IndexOfByPredicate([&Tag](const FAdaptiveMusicPushedTag& Pushed) { return Pushed.Tag == Tag; });
	if (Index == INDEX_NONE)
	{
		return;
	}
	if (--PushedTags[Index].Count <= 0)
	{
		PushedTags.RemoveAt(Index);
	}
	NotifyChanged();
}

void UAdaptiveMusicComponent::OnRep_PushedTags()
{
	NotifyChanged();
}

UAbilitySystemComponent* UAdaptiveMusicComponent::FindAbilitySystem() const
{
	const AActor* Owner = GetOwner();
	if (UAbilitySystemComponent* Found = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Owner))
	{
		return Found;
	}
	if (const APawn* Pawn = Cast<APawn>(Owner))
	{
		return UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn->GetPlayerState());
	}
	if (const AController* Controller = Cast<AController>(Owner))
	{
		if (UAbilitySystemComponent* FromPawn = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Controller->GetPawn()))
		{
			return FromPawn;
		}
		return UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Controller->PlayerState);
	}
	return nullptr;
}

// ---------------------------------------------------------------------------------------------------------
// Manual entries
// ---------------------------------------------------------------------------------------------------------

void UAdaptiveMusicComponent::ActivateMusic()
{
	SetMusicActive(true);
}

void UAdaptiveMusicComponent::DeactivateMusic()
{
	SetMusicActive(false);
}

void UAdaptiveMusicComponent::SetMusicActive(bool bActive)
{
	if (bManualActive != bActive)
	{
		bManualActive = bActive;
		NotifyChanged();
	}
}

void UAdaptiveMusicComponent::OnRep_ManualActive()
{
	NotifyChanged();
}

// ---------------------------------------------------------------------------------------------------------
// Evaluation
// ---------------------------------------------------------------------------------------------------------

bool UAdaptiveMusicComponent::EvaluateEntry(const FAdaptiveMusicEntry& Entry, const FGameplayTagContainer& OwnerTags) const
{
	if (!Entry.OnlyInLevels.IsEmpty())
	{
		const UWorld* World = GetWorld();
		const FString MapName = World ? UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) : FString();
		const bool bInLevel = Entry.OnlyInLevels.ContainsByPredicate([&MapName](const TSoftObjectPtr<UWorld>& Level)
		{
			return Level.ToSoftObjectPath().GetLongPackageName() == MapName;
		});
		if (!bInLevel)
		{
			return false;
		}
	}

	if (!Entry.BlockedByTags.IsEmpty() && OwnerTags.HasAny(Entry.BlockedByTags))
	{
		return false;
	}

	switch (Entry.When)
	{
	case EAdaptiveMusicWhen::Always:
		break;
	case EAdaptiveMusicWhen::OwnerHasTags:
		if (Entry.Tags.IsEmpty() || !OwnerTags.HasAny(Entry.Tags))
		{
			return false;
		}
		break;
	case EAdaptiveMusicWhen::Manual:
		if (!bManualActive)
		{
			return false;
		}
		break;
	}

	if (!Entry.AttributeChecks.IsEmpty())
	{
		const UAbilitySystemComponent* AbilitySystem = FindAbilitySystem();
		if (!AbilitySystem)
		{
			return false;
		}
		for (const FAdaptiveMusicAttributeCheck& Check : Entry.AttributeChecks)
		{
			if (!Check.Attribute.IsValid())
			{
				continue;
			}
			bool bFound = false;
			float Value = AbilitySystem->GetGameplayAttributeValue(Check.Attribute, bFound);
			if (!bFound)
			{
				return false;
			}
			if (Check.Of.IsValid())
			{
				bool bFoundOf = false;
				const float Of = AbilitySystem->GetGameplayAttributeValue(Check.Of, bFoundOf);
				if (!bFoundOf || FMath::IsNearlyZero(Of))
				{
					return false;
				}
				Value /= Of;
			}
			if (!AdaptiveMusicComponentPrivate::Compare(Value, Check.Compare, Check.Value))
			{
				return false;
			}
		}
	}
	return true;
}

int32 UAdaptiveMusicComponent::ComputeEntryBits() const
{
	const FGameplayTagContainer OwnerTags = GetOwnerTags();
	int32 Bits = 0;
	const int32 NumEntries = FMath::Min(Entries.Num(), AdaptiveMusicComponentPrivate::MaxEntries);
	for (int32 Index = 0; Index < NumEntries; ++Index)
	{
		if (EvaluateEntry(Entries[Index], OwnerTags))
		{
			Bits |= (1 << Index);
		}
	}
	return Bits;
}

void UAdaptiveMusicComponent::RefreshMusic()
{
	SetActiveEntryBits(ApplyHold(ComputeEntryBits()));
}

int32 UAdaptiveMusicComponent::ApplyHold(int32 RawBits)
{
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	const int32 NumEntries = FMath::Min(Entries.Num(), AdaptiveMusicComponentPrivate::MaxEntries);
	EntryLastHeld.SetNum(Entries.Num());
	int32 Bits = RawBits;
	for (int32 Index = 0; Index < NumEntries; ++Index)
	{
		const int32 Bit = 1 << Index;
		if (RawBits & Bit)
		{
			EntryLastHeld[Index] = Now;
		}
		else if ((ActiveEntryBits & Bit) && Entries[Index].HoldFor > 0.0f && (Now - EntryLastHeld[Index]) < Entries[Index].HoldFor)
		{
			Bits |= Bit;
		}
	}
	return Bits;
}

void UAdaptiveMusicComponent::SetActiveEntryBits(int32 NewBits)
{
	if (ActiveEntryBits != NewBits)
	{
		ActiveEntryBits = NewBits;
		NotifyChanged();
	}
}

void UAdaptiveMusicComponent::OnRep_ActiveEntryBits()
{
	if (ShouldEvaluateHere())
	{
		// This machine decides (a player's own thing): don't let a stale server value win.
		RefreshMusic();
	}
	NotifyChanged();
}

bool UAdaptiveMusicComponent::IsEntryActive(int32 EntryIndex) const
{
	return Entries.IsValidIndex(EntryIndex) && EntryIndex < AdaptiveMusicComponentPrivate::MaxEntries
		&& (ActiveEntryBits & (1 << EntryIndex)) != 0;
}

TArray<FName> UAdaptiveMusicComponent::GetActiveEntryNames() const
{
	TArray<FName> Names;
	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		if (IsEntryActive(Index))
		{
			Names.Add(Entries[Index].Name);
		}
	}
	return Names;
}

bool UAdaptiveMusicComponent::HasActiveEntries() const
{
	return ActiveEntryBits != 0;
}

double UAdaptiveMusicComponent::GetEntryActiveSince(int32 EntryIndex) const
{
	return EntryActiveSince.IsValidIndex(EntryIndex) ? EntryActiveSince[EntryIndex] : 0.0;
}

int32 UAdaptiveMusicComponent::GetEntryPriority(int32 EntryIndex) const
{
	if (!Entries.IsValidIndex(EntryIndex))
	{
		return 0;
	}
	const FAdaptiveMusicEntry& Entry = Entries[EntryIndex];
	return Entry.bOverridePriority ? Entry.Priority : UAdaptiveMusicSettings::Get()->GetStatePriority(Entry.State);
}

FAdaptiveMusicTransition UAdaptiveMusicComponent::GetEntryTransition(int32 EntryIndex) const
{
	if (!Entries.IsValidIndex(EntryIndex))
	{
		return FAdaptiveMusicTransition();
	}
	const FAdaptiveMusicEntry& Entry = Entries[EntryIndex];
	return (Entry.bOverrideTransition || !Entry.Song) ? Entry.Transition : Entry.Song->TransitionIn;
}

FGameplayTagContainer UAdaptiveMusicComponent::GetEntryMatchedTags(int32 EntryIndex) const
{
	if (!Entries.IsValidIndex(EntryIndex) || Entries[EntryIndex].When != EAdaptiveMusicWhen::OwnerHasTags)
	{
		return FGameplayTagContainer();
	}
	return GetOwnerTags().Filter(Entries[EntryIndex].Tags);
}

void UAdaptiveMusicComponent::NotifyChanged()
{
	// Anything that can change the result (targets, tags, manual) re-evaluates right away where this machine decides.
	if (ShouldEvaluateHere() && HasBegunPlay())
	{
		ActiveEntryBits = ApplyHold(ComputeEntryBits());
	}

	// Stamp entries that just started applying (tie break: the most recent request wins).
	if (ActiveEntryBits != SeenEntryBits)
	{
		const UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this);
		const UWorld* World = GetWorld();
		const double Now = Music ? Music->GetMusicTime() : (World ? World->GetTimeSeconds() : 0.0);
		EntryActiveSince.SetNum(Entries.Num());
		for (int32 Index = 0; Index < Entries.Num() && Index < AdaptiveMusicComponentPrivate::MaxEntries; ++Index)
		{
			const int32 Bit = 1 << Index;
			if ((ActiveEntryBits & Bit) && !(SeenEntryBits & Bit))
			{
				EntryActiveSince[Index] = Now;
			}
		}
		SeenEntryBits = ActiveEntryBits;
	}

	if (bRegistered)
	{
		if (UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this))
		{
			Music->MarkContextDirty();
		}
	}
}
