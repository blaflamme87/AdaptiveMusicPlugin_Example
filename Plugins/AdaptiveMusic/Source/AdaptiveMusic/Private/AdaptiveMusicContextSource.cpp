// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicContextSource.h"

#include "AdaptiveMusicSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicContextSource)

void UAdaptiveMusicContextSource::Initialize(UAdaptiveMusicSubsystem* InSubsystem)
{
	OwningSubsystem = InSubsystem;
}

void UAdaptiveMusicContextSource::Deinitialize()
{
	OwningSubsystem.Reset();
}

UWorld* UAdaptiveMusicContextSource::GetWorld() const
{
	const UAdaptiveMusicSubsystem* Subsystem = OwningSubsystem.Get();
	return Subsystem ? Subsystem->GetWorld() : nullptr;
}

void UAdaptiveMusicContextSource::MarkContextDirty()
{
	if (UAdaptiveMusicSubsystem* Subsystem = OwningSubsystem.Get())
	{
		Subsystem->MarkContextDirty();
	}
}

void UAdaptiveMusicContextSource::GatherPlayerContext_Implementation(APlayerController* PlayerController, FAdaptiveMusicContextBuilder& Builder)
{
}

void UAdaptiveMusicContextSource::GatherPlayerValues_Implementation(APlayerController* PlayerController, FAdaptiveMusicContextBuilder& Builder)
{
}
