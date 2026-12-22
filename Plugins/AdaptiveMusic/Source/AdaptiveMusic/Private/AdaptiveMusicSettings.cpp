// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicSettings.h"

#include "AdaptiveMusicContextSource.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicSettings)

UAdaptiveMusicSettings::UAdaptiveMusicSettings()
{
	CategoryName = TEXT("Plugins");
}

int32 UAdaptiveMusicSettings::GetStatePriority(const FGameplayTag& State) const
{
	const int32* Found = State.IsValid() ? MusicStates.Find(State) : nullptr;
	return Found ? *Found : 0;
}
