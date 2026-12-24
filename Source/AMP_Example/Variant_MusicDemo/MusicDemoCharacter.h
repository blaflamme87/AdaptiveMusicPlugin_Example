// Music demo character (C++, no GAS): the template shooter character plus mouse-wheel weapon cycling,
// a crouch toggle and healing. It has no music code yet; the Adaptive Music tutorial adds it.

#pragma once

#include "CoreMinimal.h"
#include "MusicDemoCrouchView.h"
#include "ShooterCharacter.h"
#include "MusicDemoCharacter.generated.h"

class AShooterWeapon;
class UInputAction;
struct FInputActionValue;

/**
 *  Shooter character for the music demo levels.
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

	/** Eases the first-person view down while crouched (see FMusicDemoCrouchView). */
	virtual void Tick(float DeltaSeconds) override;
	FMusicDemoCrouchView CrouchView;

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	/** Mouse wheel handler: one notch = one slot. */
	void OnCycleWeaponInput(const FInputActionValue& Value);

public:
	/** Restores up to Amount HP (never above MaxHP, never while dead). Returns the HP actually restored. */
	UFUNCTION(BlueprintCallable, Category = "Health")
	float Heal(float Amount);

	/**
	 *  Steps through weapon slots: Direction > 0 = next, < 0 = previous. The slots are
	 *  [Unarmed, then owned weapons in pickup order] and wrap around.
	 */
	UFUNCTION(BlueprintCallable, Category = "Input")
	void CycleWeapon(int32 Direction);
};
