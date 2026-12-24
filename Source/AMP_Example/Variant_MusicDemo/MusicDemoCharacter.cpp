// Music demo character (C++, no GAS). See MusicDemoCharacter.h.

#include "MusicDemoCharacter.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "ShooterWeapon.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "MusicDemoWeaponCycling.h"

AMusicDemoCharacter::AMusicDemoCharacter()
{
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
}

float AMusicDemoCharacter::Heal(float Amount)
{
	if (Amount <= 0.f || IsDead() || CurrentHP >= MaxHP)
	{
		return 0.f;
	}

	const float OldHP = CurrentHP;
	CurrentHP = FMath::Min(MaxHP, CurrentHP + Amount);

	// Same HUD update the base class does after damage.
	OnDamaged.Broadcast(MaxHP > 0.f ? CurrentHP / MaxHP : 0.f);

	return CurrentHP - OldHP;
}

void AMusicDemoCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		return;
	}

	// The template binds its swap key (Left Shift) to AShooterCharacter::DoSwitchWeapon. The music demo
	// cycles with the mouse wheel only, and the template's swap can't handle Unarmed, so remove that binding.
	if (SwitchWeaponAction)
	{
		TArray<uint32> Handles;
		for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding : Input->GetActionEventBindings())
		{
			if (Binding->GetAction() == SwitchWeaponAction)
			{
				Handles.Add(Binding->GetHandle());
			}
		}
		for (const uint32 Handle : Handles)
		{
			Input->RemoveBindingByHandle(Handle);
		}
	}

	if (CycleWeaponAction)
	{
		Input->BindAction(CycleWeaponAction, ETriggerEvent::Triggered, this, &AMusicDemoCharacter::OnCycleWeaponInput);
	}
	if (CrouchAction)
	{
		Input->BindAction(CrouchAction, ETriggerEvent::Started, this, &AMusicDemoCharacter::OnCrouchPressed);
	}
	if (JumpAction)
	{
		// Jump while crouched: stand up now, so the jump the base class just asked for can happen.
		// (ACharacter can't jump while crouched, and ACharacter::UnCrouch only stands up on the next movement update,
		// after the jump press has already been dropped.)
		Input->BindActionValueLambda(JumpAction, ETriggerEvent::Started, [this](const FInputActionValue&)
		{
			if (bIsCrouched)
			{
				UnCrouch();
				GetCharacterMovement()->UnCrouch(false);
			}
		});
	}
}

void AMusicDemoCharacter::OnCycleWeaponInput(const FInputActionValue& Value)
{
	const float Axis = Value.Get<float>();
	if (!FMath::IsNearlyZero(Axis))
	{
		CycleWeapon(Axis > 0.f ? 1 : -1);
	}
}

void AMusicDemoCharacter::CycleWeapon(int32 Direction)
{
	if (IsDead())
	{
		return;
	}

	AShooterWeapon* NewWeapon = MusicDemoWeaponCycling::GetCycleTarget(OwnedWeapons, CurrentWeapon, Direction);
	if (NewWeapon == CurrentWeapon)
	{
		return;
	}

	if (CurrentWeapon)
	{
		CurrentWeapon->DeactivateWeapon();
	}

	CurrentWeapon = NewWeapon;

	if (CurrentWeapon)
	{
		// Calls OnWeaponActivated: anim classes and HUD ammo.
		CurrentWeapon->ActivateWeapon(PlayerTag);
	}
	else
	{
		// Unarmed: back to the character's own anims, and an empty ammo counter.
		MusicDemoWeaponCycling::RestoreDefaultAnimClasses(this, GetFirstPersonMesh());
		OnBulletCountUpdated.Broadcast(0, 0);
	}
}

void AMusicDemoCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	CrouchView.Tick(*this, GetFirstPersonMesh(), DeltaSeconds);
}
