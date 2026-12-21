// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Templates/SubclassOf.h"
#include "ShooterWeaponHolder.generated.h"

class AShooterWeapon;
class UAnimMontage;


// Blueprintable so a Blueprint-only character can hold the shooter weapons too.
// C++ implementers override the *_Implementation functions; callers use IShooterWeaponHolder::Execute_*.
UINTERFACE(MinimalAPI, Blueprintable)
class UShooterWeaponHolder : public UInterface
{
	GENERATED_BODY()
};

/**
 *  Common interface for Shooter Game weapon holder classes
 */
class AMP_EXAMPLE_API IShooterWeaponHolder
{
	GENERATED_BODY()

public:

	/** Attaches a weapon's meshes to the owner */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Weapon Holder")
	void AttachWeaponMeshes(AShooterWeapon* Weapon);

	/** Plays the firing montage for the weapon */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Weapon Holder")
	void PlayFiringMontage(UAnimMontage* Montage);

	/** Applies weapon recoil to the owner */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Weapon Holder")
	void AddWeaponRecoil(float Recoil);

	/** Updates the weapon's HUD with the current ammo count */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Weapon Holder")
	void UpdateWeaponHUD(int32 CurrentAmmo, int32 MagazineSize);

	/** Calculates and returns the aim location for the weapon */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Weapon Holder")
	FVector GetWeaponTargetLocation();

	/** Gives a weapon of this class to the owner */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Weapon Holder")
	void AddWeaponClass(TSubclassOf<AShooterWeapon> WeaponClass);

	/** Activates the passed weapon */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Weapon Holder")
	void OnWeaponActivated(AShooterWeapon* Weapon);

	/** Deactivates the passed weapon */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Weapon Holder")
	void OnWeaponDeactivated(AShooterWeapon* Weapon);

	/** Notifies the owner that the weapon cooldown has expired and it's ready to shoot again */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Weapon Holder")
	void OnSemiWeaponRefire();
};
