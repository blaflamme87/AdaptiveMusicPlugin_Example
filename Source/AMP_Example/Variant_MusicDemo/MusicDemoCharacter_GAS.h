// Music demo, PULL style: a GAS character. It never talks to the music system directly. It puts its state on
// its AbilitySystemComponent as gameplay tags and attributes, and the music system reads the local player's
// ability system every tick (Music component entries can check its tags and attributes).

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameplayEffectTypes.h"
#include "GameplayTagContainer.h"
#include "MusicDemoCrouchView.h"
#include "ShooterCharacter.h"
#include "MusicDemoCharacter_GAS.generated.h"

class AShooterWeapon;
class UInputAction;
struct FInputActionValue;
class UAbilitySystemComponent;
class UGameplayEffect;
class UMusicDemoAttributeSet;

/**
 *  Shooter character whose health lives in GAS (UMusicDemoAttributeSet) and whose music state is loose
 *  gameplay tags on its own ASC. The music system PULLS from the ASC.
 *
 *  Compare with AMusicDemoCharacter: there's no tag cleanup on death or respawn here, because the ASC is
 *  on the pawn and dies with it. The next pawn's ASC starts clean.
 */
UCLASS(abstract)
class AMP_EXAMPLE_API AMusicDemoCharacter_GAS : public AShooterCharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

	/** Ability system for this pawn. Lives on the pawn, so it is destroyed (with its tags) on death. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Abilities", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	/** Health / MaxHealth. MaxHealth is initialised from the base class MaxHP. */
	UPROPERTY()
	TObjectPtr<UMusicDemoAttributeSet> Attributes;

public:
	AMusicDemoCharacter_GAS();

	//~Begin IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~End IAbilitySystemInterface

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

	/** Tag added to the ASC while a weapon of this class (or a child class) is held. Set the weapon Blueprints here. */
	UPROPERTY(EditDefaultsOnly, Category = "Music", meta = (ForceInlineRow))
	TMap<TSubclassOf<AShooterWeapon>, FGameplayTag> WeaponMusicTags;

	/** Tag added while the character is jumping or falling. */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag AirborneTag;

	/** Tag added while the character is crouched. */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag CrouchTag;

	/** Tag added while health is at or below HurtThreshold (and the character is alive). */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag HurtTag;

	/** Tag added when the character dies. */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag DeadTag;

	/** Health fraction (0-1) at or below which HurtTag is added. */
	UPROPERTY(EditDefaultsOnly, Category = "Music", meta = (ClampMin = 0, ClampMax = 1))
	float HurtThreshold = 0.5f;

	/** Effect applied by TakeDamage. Must read SetByCaller Data.Damage as a NEGATIVE Health modifier. */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	//~Begin APawn / AActor interface
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;
	//~End APawn / AActor interface

public:
	/** Routes damage through GAS. Does NOT call Super: health lives in the attribute set now. */
	virtual float TakeDamage(float Damage, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/**
	 *  Restores up to Amount HP through GAS (the damage effect with a positive magnitude; the attribute set
	 *  clamps at MaxHealth). Does nothing while dead. Returns the HP actually restored.
	 */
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
	/** Health attribute changed: mirror it into the base class, update the HUD, hurt/dead tags and death. */
	void OnHealthChanged(const FOnAttributeChangeData& Data);

	/** Adds or removes a loose tag on our ASC (count 1 or 0, so repeated calls are safe). */
	void SetMusicTag(const FGameplayTag& Tag, bool bOn);

	/** Returns the music tag for a weapon, walking up its class hierarchy. */
	FGameplayTag FindWeaponTag(const AShooterWeapon* Weapon) const;

private:
	FDelegateHandle HealthChangedHandle;

	bool bDeathHandled = false;
};
