// Music demo, PUSH style: no GAS. The character tells the music system what changed by calling
// AddMusicTag / RemoveMusicTag on the Music component (UAdaptiveMusicComponent) that lives on its
// PlayerController.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "MusicDemoCrouchView.h"
#include "ShooterCharacter.h"
#include "MusicDemoCharacter.generated.h"

class AShooterWeapon;
class UInputAction;
struct FInputActionValue;
class UAdaptiveMusicComponent;

/**
 *  Shooter character that PUSHES its music tags into the controller's Music component.
 *
 *  Teaching point: the PlayerController (and its music component) outlives this pawn. When the pawn dies
 *  and respawns, anything we pushed would stay on the controller forever, so we remember every tag we
 *  added (PushedTags) and remove them all when we are unpossessed or destroyed.
 */
UCLASS(abstract)
class AMP_EXAMPLE_API AMusicDemoCharacter : public AShooterCharacter
{
	GENERATED_BODY()

public:
	AMusicDemoCharacter();

protected:
	/** Axis 1D action that cycles weapons (mouse wheel). Positive = next, negative = previous. */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<UInputAction> CycleWeaponAction;

	/** Press to crouch, press again to stand. Jumping while crouched stands up and jumps. */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<UInputAction> CrouchAction;

	void OnCrouchPressed() { if (bIsCrouched) { UnCrouch(); } else { Crouch(); } }

	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

	/** Eases the first-person view down while crouched (see FMusicDemoCrouchView). */
	virtual void Tick(float DeltaSeconds) override;
	FMusicDemoCrouchView CrouchView;

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	/** Mouse wheel handler: one notch = one slot. */
	void OnCycleWeaponInput(const FInputActionValue& Value);

	/** Music tag pushed while a weapon of this class (or a child class) is held. Set the weapon Blueprints here. */
	UPROPERTY(EditDefaultsOnly, Category = "Music", meta = (ForceInlineRow))
	TMap<TSubclassOf<AShooterWeapon>, FGameplayTag> WeaponMusicTags;

	/** Pushed while the character is jumping or falling. */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag AirborneTag;

	/** Pushed while the character is crouched. */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag CrouchTag;

	/** Pushed while health is at or below HurtThreshold (and the character is alive). */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag HurtTag;

	/** Pushed when the character dies. Cleared when the dead pawn is destroyed and a new one spawns. */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag DeadTag;

	/** Health fraction (0-1) at or below which HurtTag is pushed. */
	UPROPERTY(EditDefaultsOnly, Category = "Music", meta = (ClampMin = 0, ClampMax = 1))
	float HurtThreshold = 0.5f;

	//~Begin APawn / AActor interface
	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;
	//~End APawn / AActor interface

public:
	virtual float TakeDamage(float Damage, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** Restores up to Amount HP (never above MaxHP, never while dead). Returns the HP actually restored. */
	UFUNCTION(BlueprintCallable, Category = "Health")
	float Heal(float Amount);

	/**
	 *  Steps through weapon slots: Direction > 0 = next, < 0 = previous. The slots are
	 *  [Unarmed, then owned weapons in pickup order] and wrap around. Unarmed removes every weapon music tag.
	 */
	UFUNCTION(BlueprintCallable, Category = "Input")
	void CycleWeapon(int32 Direction);

	//~Begin IShooterWeaponHolder interface
	virtual void OnWeaponActivated_Implementation(AShooterWeapon* Weapon) override;
	virtual void OnWeaponDeactivated_Implementation(AShooterWeapon* Weapon) override;
	//~End IShooterWeaponHolder interface

protected:
	/** Finds the music component on our controller. Returns null (and warns once) if there isn't one. */
	UAdaptiveMusicComponent* GetMusicComponent();

	/** Turns a pushed tag on or off. Safe to call repeatedly: each tag is pushed at most once. */
	void SetPushedTag(const FGameplayTag& Tag, bool bOn);

	/** Returns the music tag for a weapon, walking up its class hierarchy. */
	FGameplayTag FindWeaponTag(const AShooterWeapon* Weapon) const;

	/** Pushes the hurt/dead tags for the current health. */
	void PushHealth();

	/** Removes everything this pawn pushed. */
	void ClearAllPushedMusic();

private:
	/** Every tag this pawn currently has pushed onto the controller's music component. */
	FGameplayTagContainer PushedTags;

	/** The component we pushed into. Kept so EndPlay can clean up after the controller link is gone. */
	TWeakObjectPtr<UAdaptiveMusicComponent> CachedMusicComponent;

	bool bWarnedNoMusicComponent = false;
};
