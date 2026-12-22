// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicDirectorComponent.h"

#include "AdaptiveMusicDirectorConfig.h"
#include "AdaptiveMusicSubsystem.h"
#include "Engine/World.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicDirectorComponent)

UAdaptiveMusicDirectorComponent::UAdaptiveMusicDirectorComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAdaptiveMusicDirectorComponent::BeginPlay()
{
	Super::BeginPlay();

	// Music is client side; dedicated servers have no music subsystem.
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UWorld* World = GetWorld())
		{
			if (UAdaptiveMusicSubsystem* MusicSubsystem = UAdaptiveMusicSubsystem::Get(World))
			{
				MusicSubsystem->SetDirectorConfig(DirectorConfig);
			}
		}
	}
}

void UAdaptiveMusicDirectorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (UWorld* World = GetWorld())
		{
			if (UAdaptiveMusicSubsystem* MusicSubsystem = UAdaptiveMusicSubsystem::Get(World))
			{
				// Only clear our own config: with seamless travel the next level's director may already have set its own.
				if (MusicSubsystem->GetDirectorConfig() == DirectorConfig)
				{
					MusicSubsystem->ClearDirectorConfig();
				}
			}
		}
	}

	Super::EndPlay(EndPlayReason);
}
