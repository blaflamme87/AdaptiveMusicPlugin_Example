// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicTags.h"

namespace AdaptiveMusicTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Music_Lock, "Music.Lock", "Parent of the music layer lock tags.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Music_Lock_Enable, "Music.Lock.Enable", "Music layer: rules can't turn this layer on or off.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Music_Lock_Variant, "Music.Lock.Variant", "Music layer: rules can't change this layer's variant.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Music_Lock_Filter, "Music.Lock.Filter", "Music layer: rules can't change this layer's low-pass cutoff.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Music_Lock_Gain, "Music.Lock.Gain", "Music layer: rules can't change this layer's gain.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Music_Lock_Suppress, "Music.Lock.Suppress", "Music layer: other layers' variants can't suppress this layer.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Music_Value_HealthPct, "Music.Value.HealthPct", "Music value: health as 0..1 (player or focus side).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Music_Value_ShieldPct, "Music.Value.ShieldPct", "Music value: shield as 0..1 (player or focus side).");
}
