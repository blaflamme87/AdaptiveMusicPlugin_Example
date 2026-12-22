// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicComponent.h"

#include "AdaptiveMusicSettings.h"
#include "AdaptiveMusicSongDefinition.h"
#include "AdaptiveMusicSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "GameplayTagAssetInterface.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicComponent)

UAdaptiveMusicComponent::UAdaptiveMusicComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Ticks only when it reads the owner's tags (see BeginPlay).
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

void UAdaptiveMusicComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, bManualActive);
	DOREPLIFETIME(ThisClass, CurrentMode);
}

void UAdaptiveMusicComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if (Activation == EAdaptiveMusicActivation::WhilePlayerInside && Owner)
	{
		Owner->OnActorBeginOverlap.AddDynamic(this, &ThisClass::OnOwnerBeginOverlap);
		Owner->OnActorEndOverlap.AddDynamic(this, &ThisClass::OnOwnerEndOverlap);

		// A player who starts inside never gets a begin-overlap event.
		TArray<AActor*> Overlapping;
		Owner->GetOverlappingActors(Overlapping);
		for (AActor* Actor : Overlapping)
		{
			if (IsLocalPlayerPawn(Actor))
			{
				PlayersInside.AddUnique(Actor);
			}
		}
	}

	// Music is client side; dedicated servers have no music subsystem (Get returns null there).
	if (UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this))
	{
		bRegistered = true;
		if (UsesOwnerTags())
		{
			RefreshFromOwnerTags();
			SetComponentTickInterval(FMath::Max(0.0f, TagCheckInterval));
			SetComponentTickEnabled(true);
		}
		RefreshActiveSince();
		Music->RegisterMusicComponent(this);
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
	if (AActor* Owner = GetOwner())
	{
		Owner->OnActorBeginOverlap.RemoveDynamic(this, &ThisClass::OnOwnerBeginOverlap);
		Owner->OnActorEndOverlap.RemoveDynamic(this, &ThisClass::OnOwnerEndOverlap);
	}
	PlayersInside.Reset();

	Super::EndPlay(EndPlayReason);
}

void UAdaptiveMusicComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bRegistered)
	{
		RefreshFromOwnerTags();
	}
}

bool UAdaptiveMusicComponent::UsesOwnerTags() const
{
	if (Activation == EAdaptiveMusicActivation::WhileOwnerHasTags)
	{
		return true;
	}
	return Modes.ContainsByPredicate([](const FAdaptiveMusicMode& Mode) { return !Mode.OwnerTags.IsEmpty(); });
}

FGameplayTagContainer UAdaptiveMusicComponent::GetOwnerTags() const
{
	FGameplayTagContainer Result;

	auto AddFromActor = [&Result](const AActor* Actor)
	{
		if (!Actor)
		{
			return;
		}
		if (const IGameplayTagAssetInterface* TagActor = Cast<IGameplayTagAssetInterface>(Actor))
		{
			FGameplayTagContainer Tags;
			TagActor->GetOwnedGameplayTags(Tags);
			Result.AppendTags(Tags);
		}
		// Ability system components (and any other tag-owning component).
		for (const UActorComponent* Component : Actor->GetComponents())
		{
			if (const IGameplayTagAssetInterface* TagComponent = Cast<IGameplayTagAssetInterface>(Component))
			{
				FGameplayTagContainer Tags;
				TagComponent->GetOwnedGameplayTags(Tags);
				Result.AppendTags(Tags);
			}
		}
	};

	const AActor* Owner = GetOwner();
	AddFromActor(Owner);
	// Players often keep their ability system on the player state.
	if (const APawn* Pawn = Cast<APawn>(Owner))
	{
		AddFromActor(Pawn->GetPlayerState());
	}
	return Result;
}

void UAdaptiveMusicComponent::RefreshFromOwnerTags()
{
	const FGameplayTagContainer OwnerTagSet = GetOwnerTags();

	const bool bNewActive = Activation == EAdaptiveMusicActivation::WhileOwnerHasTags
		&& OwnerTagSet.HasAny(ActivationTags);

	int32 NewModeIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Modes.Num(); ++Index)
	{
		if (!Modes[Index].OwnerTags.IsEmpty() && OwnerTagSet.HasAny(Modes[Index].OwnerTags))
		{
			NewModeIndex = Index;
			break;
		}
	}

	if (bNewActive != bOwnerTagsActive || NewModeIndex != TagModeIndex)
	{
		bOwnerTagsActive = bNewActive;
		TagModeIndex = NewModeIndex;
		NotifyChanged();
	}
}

bool UAdaptiveMusicComponent::IsLocalPlayerPawn(const AActor* Actor)
{
	const APawn* Pawn = Cast<APawn>(Actor);
	return Pawn && Pawn->IsPlayerControlled() && Pawn->IsLocallyControlled();
}

void UAdaptiveMusicComponent::OnOwnerBeginOverlap(AActor* OverlappedActor, AActor* OtherActor)
{
	if (IsLocalPlayerPawn(OtherActor) && !PlayersInside.Contains(OtherActor))
	{
		PlayersInside.Add(OtherActor);
		NotifyChanged();
	}
}

void UAdaptiveMusicComponent::OnOwnerEndOverlap(AActor* OverlappedActor, AActor* OtherActor)
{
	if (PlayersInside.Remove(OtherActor) > 0)
	{
		NotifyChanged();
	}
}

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

bool UAdaptiveMusicComponent::IsMusicActive() const
{
	if (!bRegistered)
	{
		return false;
	}
	switch (Activation)
	{
	case EAdaptiveMusicActivation::Always:
		return true;
	case EAdaptiveMusicActivation::WhilePlayerInside:
		for (const TWeakObjectPtr<AActor>& Player : PlayersInside)
		{
			if (Player.IsValid())
			{
				return true;
			}
		}
		return false;
	case EAdaptiveMusicActivation::WhileOwnerHasTags:
		return bOwnerTagsActive;
	case EAdaptiveMusicActivation::Manual:
	default:
		return bManualActive;
	}
}

int32 UAdaptiveMusicComponent::GetSongPriority() const
{
	return bOverridePriority ? Priority : UAdaptiveMusicSettings::Get()->GetStatePriority(State);
}

FAdaptiveMusicTransition UAdaptiveMusicComponent::GetSongTransition() const
{
	const UAdaptiveMusicSongDefinition* ActiveSong = GetActiveSong();
	if (bOverrideTransition || !ActiveSong)
	{
		return Transition;
	}
	return ActiveSong->TransitionIn;
}

void UAdaptiveMusicComponent::SetMusicMode(FName ModeName)
{
	if (CurrentMode != ModeName)
	{
		CurrentMode = ModeName;
		NotifyChanged();
	}
}

void UAdaptiveMusicComponent::OnRep_CurrentMode()
{
	NotifyChanged();
}

FName UAdaptiveMusicComponent::GetMusicMode() const
{
	const FAdaptiveMusicMode* Mode = GetActiveMode();
	return Mode ? Mode->Name : NAME_None;
}

const FAdaptiveMusicMode* UAdaptiveMusicComponent::GetActiveMode() const
{
	if (Modes.IsValidIndex(TagModeIndex))
	{
		return &Modes[TagModeIndex];
	}
	if (CurrentMode.IsNone())
	{
		return nullptr;
	}
	return Modes.FindByPredicate([this](const FAdaptiveMusicMode& Mode) { return Mode.Name == CurrentMode; });
}

UAdaptiveMusicSongDefinition* UAdaptiveMusicComponent::GetActiveSong() const
{
	const FAdaptiveMusicMode* Mode = GetActiveMode();
	return (Mode && Mode->Song) ? Mode->Song.Get() : Song.Get();
}

FGameplayTagContainer UAdaptiveMusicComponent::GetActiveLayers() const
{
	FGameplayTagContainer Result = Layers;
	if (const FAdaptiveMusicMode* Mode = GetActiveMode())
	{
		Result.AppendTags(Mode->Layers);
	}
	return Result;
}

void UAdaptiveMusicComponent::RefreshActiveSince()
{
	const bool bActive = IsMusicActive();
	if (bActive && !bWasActive)
	{
		const UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this);
		ActiveSince = Music ? Music->GetMusicTime() : 0.0;
	}
	bWasActive = bActive;
}

void UAdaptiveMusicComponent::NotifyChanged()
{
	RefreshActiveSince();
	if (bRegistered)
	{
		if (UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this))
		{
			Music->MarkContextDirty();
		}
	}
}
