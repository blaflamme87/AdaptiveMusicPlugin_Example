// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "NativeGameplayTags.h"

/** Native tags of the adaptive music system (layer locks and named values). The structural Music.* tags live in the tag ini. */
namespace AdaptiveMusicTags
{
	ADAPTIVEMUSIC_API	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Music_Lock);
	ADAPTIVEMUSIC_API	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Music_Lock_Enable);
	ADAPTIVEMUSIC_API	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Music_Lock_Variant);
	ADAPTIVEMUSIC_API	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Music_Lock_Filter);
	ADAPTIVEMUSIC_API	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Music_Lock_Gain);
	ADAPTIVEMUSIC_API	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Music_Lock_Suppress);
	ADAPTIVEMUSIC_API	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Music_Value_HealthPct);
	ADAPTIVEMUSIC_API	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Music_Value_ShieldPct);
}
