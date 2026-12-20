// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Components/ActorComponent.h"

#include "AdaptiveMusicDirectorComponent.generated.h"

class UAdaptiveMusicDirectorConfig;

/**
 * Added to an actor (the game state, from an experience). Hands its DirectorConfig to the music subsystem on clients
 * (non-dedicated) for as long as the experience is active.
 */
UCLASS(Blueprintable, ClassGroup = (Music), meta = (BlueprintSpawnableComponent))
class ADAPTIVEMUSIC_API UAdaptiveMusicDirectorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAdaptiveMusicDirectorComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~UActorComponent interface
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~End of UActorComponent interface

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Music")
	TObjectPtr<UAdaptiveMusicDirectorConfig> DirectorConfig;
};
