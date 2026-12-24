// Music demo, PUSH style character.

#include "MusicDemoCharacter.h"

#include "AdaptiveMusicComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "MusicDemoTags.h"
#include "ShooterWeapon.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "MusicDemoWeaponCycling.h"

DEFINE_LOG_CATEGORY_STATIC(LogMusicDemo, Log, All);

AMusicDemoCharacter::AMusicDemoCharacter()
{
	AirborneTag = MusicDemoTags::Player_State_Airborne;
	CrouchTag = MusicDemoTags::Player_State_Crouching;
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
	HurtTag = MusicDemoTags::Player_State_Hurt;
	DeadTag = MusicDemoTags::Player_State_Dead;
}

UAdaptiveMusicComponent* AMusicDemoCharacter::GetMusicComponent()
{
	if (AController* PC = GetController())
	{
		if (UAdaptiveMusicComponent* Music = PC->FindComponentByClass<UAdaptiveMusicComponent>())
		{
			CachedMusicComponent = Music;
			return Music;
		}

		if (!bWarnedNoMusicComponent)
		{
			bWarnedNoMusicComponent = true;
			UE_LOG(LogMusicDemo, Warning, TEXT("%s: controller %s has no Music component, so music tags will not be pushed."),
				*GetName(), *PC->GetName());
		}
	}

	// Not possessed (or no component): fall back to whatever we pushed into before, for cleanup.
	return CachedMusicComponent.Get();
}

void AMusicDemoCharacter::SetPushedTag(const FGameplayTag& Tag, bool bOn)
{
	if (!Tag.IsValid() || PushedTags.HasTagExact(Tag) == bOn)
	{
		return;
	}

	UAdaptiveMusicComponent* Music = GetMusicComponent();
	if (!Music)
	{
		return;
	}

	// The Music component counts adds/removes, so we must pair them exactly. PushedTags guarantees that.
	if (bOn)
	{
		Music->AddMusicTag(Tag);
		PushedTags.AddTag(Tag);
	}
	else
	{
		Music->RemoveMusicTag(Tag);
		PushedTags.RemoveTag(Tag);
	}
}

FGameplayTag AMusicDemoCharacter::FindWeaponTag(const AShooterWeapon* Weapon) const
{
	if (!Weapon)
	{
		return FGameplayTag();
	}

	// Walk up the class chain so a child Blueprint of BP_ShooterWeapon_Rifle still counts as the rifle.
	for (UClass* Class = Weapon->GetClass(); Class; Class = Class->GetSuperClass())
	{
		if (const FGameplayTag* Found = WeaponMusicTags.Find(Class))
		{
			return *Found;
		}
	}
	return FGameplayTag();
}

void AMusicDemoCharacter::PushHealth()
{
	// Before BeginPlay the base class hasn't filled CurrentHP yet (it reads as 0 = "dead").
	if (!HasActorBegunPlay())
	{
		return;
	}

	const float HealthPct = MaxHP > 0.f ? FMath::Clamp(CurrentHP / MaxHP, 0.f, 1.f) : 0.f;
	const bool bDead = IsDead();

	SetPushedTag(HurtTag, !bDead && HealthPct <= HurtThreshold);
	SetPushedTag(DeadTag, bDead);
}

void AMusicDemoCharacter::ClearAllPushedMusic()
{
	UAdaptiveMusicComponent* Music = GetMusicComponent();
	if (Music)
	{
		for (const FGameplayTag& Tag : PushedTags)
		{
			Music->RemoveMusicTag(Tag);
		}
	}
	PushedTags.Reset();
	CachedMusicComponent.Reset();
}

void AMusicDemoCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Pawns placed in the level can be possessed before BeginPlay; push health now that it is valid.
	if (GetController())
	{
		PushHealth();
	}
}

void AMusicDemoCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	// A fresh pawn starts at full health, on the ground (or not), holding whatever it already has.
	bWarnedNoMusicComponent = false;
	PushHealth();
	SetPushedTag(AirborneTag, GetCharacterMovement() && GetCharacterMovement()->IsFalling());
	if (CurrentWeapon)
	{
		SetPushedTag(FindWeaponTag(CurrentWeapon), true);
	}
}

void AMusicDemoCharacter::UnPossessed()
{
	// Clean up BEFORE Super: Super clears our Controller, and the music component lives on it.
	// The PlayerController survives this pawn; without this, our tags would leak into the next life.
	ClearAllPushedMusic();

	Super::UnPossessed();
}

void AMusicDemoCharacter::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	// Usually UnPossessed already did this. This covers pawns destroyed while still possessed.
	ClearAllPushedMusic();

	Super::EndPlay(EndPlayReason);
}

void AMusicDemoCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);

	if (GetController())
	{
		SetPushedTag(AirborneTag, GetCharacterMovement() && GetCharacterMovement()->IsFalling());
	}
}

float AMusicDemoCharacter::TakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// The base class owns health and death. We only report the result.
	const float Applied = Super::TakeDamage(Damage, DamageEvent, EventInstigator, DamageCauser);
	PushHealth();
	return Applied;
}

float AMusicDemoCharacter::Heal(float Amount)
{
	if (Amount <= 0.f || IsDead() || CurrentHP >= MaxHP)
	{
		return 0.f;
	}

	const float OldHP = CurrentHP;
	CurrentHP = FMath::Min(MaxHP, CurrentHP + Amount);

	// Same HUD update the base class does after damage, then tell the music (clears Hurt above the threshold).
	OnDamaged.Broadcast(MaxHP > 0.f ? CurrentHP / MaxHP : 0.f);
	PushHealth();

	return CurrentHP - OldHP;
}

void AMusicDemoCharacter::OnWeaponActivated_Implementation(AShooterWeapon* Weapon)
{
	Super::OnWeaponActivated_Implementation(Weapon);
	SetPushedTag(FindWeaponTag(Weapon), true);
}

void AMusicDemoCharacter::OnWeaponDeactivated_Implementation(AShooterWeapon* Weapon)
{
	Super::OnWeaponDeactivated_Implementation(Weapon);
	SetPushedTag(FindWeaponTag(Weapon), false);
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

	// Deactivate calls OnWeaponDeactivated, which removes the old weapon's music tag.
	if (CurrentWeapon)
	{
		CurrentWeapon->DeactivateWeapon();
	}

	CurrentWeapon = NewWeapon;

	if (CurrentWeapon)
	{
		// Calls OnWeaponActivated: anim classes, HUD ammo and the new weapon's music tag.
		CurrentWeapon->ActivateWeapon(PlayerTag);
	}
	else
	{
		// Unarmed: back to the character's own anims, and an empty ammo counter.
		MusicDemoWeaponCycling::RestoreDefaultAnimClasses(this, GetFirstPersonMesh());
		OnBulletCountUpdated.Broadcast(0, 0);
	}
}

void AMusicDemoCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (GetController())
	{
		SetPushedTag(CrouchTag, true);
	}
}

void AMusicDemoCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (GetController())
	{
		SetPushedTag(CrouchTag, false);
	}
}

void AMusicDemoCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	CrouchView.Tick(*this, GetFirstPersonMesh(), DeltaSeconds);
}
