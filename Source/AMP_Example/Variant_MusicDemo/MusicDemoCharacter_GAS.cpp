// Music demo, PULL style GAS character.

#include "MusicDemoCharacter_GAS.h"

#include "AbilitySystemComponent.h"
#include "AdaptiveMusicSubsystem.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "MusicContextSource_AbilitySystem.h"
#include "MusicDemoAttributeSet.h"
#include "MusicDemoGE_Damage.h"
#include "MusicDemoTags.h"
#include "ShooterWeapon.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "MusicDemoWeaponCycling.h"

DEFINE_LOG_CATEGORY_STATIC(LogMusicDemoGAS, Log, All);

AMusicDemoCharacter_GAS::AMusicDemoCharacter_GAS()
{
	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	AbilitySystem->SetIsReplicated(true);
	AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);

	// Attribute sets created as default subobjects of the ASC's owner are registered with it automatically.
	Attributes = CreateDefaultSubobject<UMusicDemoAttributeSet>(TEXT("Attributes"));

	AirborneTag = MusicDemoTags::Player_State_Airborne;
	HurtTag = MusicDemoTags::Player_State_Hurt;
	DeadTag = MusicDemoTags::Player_State_Dead;
	DamageEffectClass = UMusicDemoGE_Damage::StaticClass();
	MusicContextSourceClass = UMusicContextSource_AbilitySystem::StaticClass();
}

UAbilitySystemComponent* AMusicDemoCharacter_GAS::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void AMusicDemoCharacter_GAS::BeginPlay()
{
	// Super sets CurrentHP = MaxHP and updates the HUD.
	Super::BeginPlay();

	// The ASC is on the pawn, so the pawn is both owner and avatar.
	AbilitySystem->InitAbilityActorInfo(this, this);

	// Seed GAS health from the template's MaxHP so both demo characters have the same health.
	AbilitySystem->SetNumericAttributeBase(UMusicDemoAttributeSet::GetMaxHealthAttribute(), MaxHP);
	AbilitySystem->SetNumericAttributeBase(UMusicDemoAttributeSet::GetHealthAttribute(), MaxHP);

	HealthChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(UMusicDemoAttributeSet::GetHealthAttribute())
		.AddUObject(this, &AMusicDemoCharacter_GAS::OnHealthChanged);

	SetMusicTag(AirborneTag, GetCharacterMovement() && GetCharacterMovement()->IsFalling());
}

void AMusicDemoCharacter_GAS::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	UnregisterMusicContextSource();

	if (AbilitySystem)
	{
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UMusicDemoAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void AMusicDemoCharacter_GAS::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	// Music is per local player: only the pawn a local player is driving feeds the music.
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		RegisterMusicContextSource();
	}
	else
	{
		UnregisterMusicContextSource();
	}
}

void AMusicDemoCharacter_GAS::UnPossessed()
{
	UnregisterMusicContextSource();
	Super::UnPossessed();
}

void AMusicDemoCharacter_GAS::RegisterMusicContextSource()
{
	if (MusicContextSource || !MusicContextSourceClass)
	{
		return;
	}

	UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this);
	if (!Music)
	{
		UE_LOG(LogMusicDemoGAS, Warning, TEXT("%s: no AdaptiveMusicSubsystem in this world, so music context is not registered."), *GetName());
		return;
	}

	MusicContextSource = NewObject<UAdaptiveMusicContextSource>(this, MusicContextSourceClass);
	Music->RegisterContextSource(MusicContextSource);
}

void AMusicDemoCharacter_GAS::UnregisterMusicContextSource()
{
	if (!MusicContextSource)
	{
		return;
	}

	if (UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this))
	{
		Music->UnregisterContextSource(MusicContextSource);
	}
	MusicContextSource = nullptr;
}

void AMusicDemoCharacter_GAS::SetMusicTag(const FGameplayTag& Tag, bool bOn)
{
	if (Tag.IsValid() && AbilitySystem)
	{
		// That's the whole "music hookup" on the GAS side: put a tag on the ASC. The context source does the rest.
		AbilitySystem->SetLooseGameplayTagCount(Tag, bOn ? 1 : 0);
	}
}

FGameplayTag AMusicDemoCharacter_GAS::FindWeaponTag(const AShooterWeapon* Weapon) const
{
	if (!Weapon)
	{
		return FGameplayTag();
	}

	for (UClass* Class = Weapon->GetClass(); Class; Class = Class->GetSuperClass())
	{
		if (const FGameplayTag* Found = WeaponMusicTags.Find(Class))
		{
			return *Found;
		}
	}
	return FGameplayTag();
}

float AMusicDemoCharacter_GAS::TakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bDeathHandled || Damage <= 0.f || !AbilitySystem || !DamageEffectClass)
	{
		return 0.f;
	}

	FGameplayEffectContextHandle Context = AbilitySystem->MakeEffectContext();
	Context.AddInstigator(EventInstigator ? EventInstigator->GetPawn() : nullptr, DamageCauser);

	const FGameplayEffectSpecHandle Spec = AbilitySystem->MakeOutgoingSpec(DamageEffectClass, 1.f, Context);
	if (Spec.IsValid())
	{
		// The effect ADDS this to Health, so damage goes in negative.
		Spec.Data->SetSetByCallerMagnitude(MusicDemoTags::Data_Damage, -Damage);
		AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}

	// OnHealthChanged handles the HUD, tags and death.
	return Damage;
}

float AMusicDemoCharacter_GAS::Heal(float Amount)
{
	if (Amount <= 0.f || bDeathHandled || !AbilitySystem || !DamageEffectClass)
	{
		return 0.f;
	}

	const float Health = AbilitySystem->GetNumericAttribute(UMusicDemoAttributeSet::GetHealthAttribute());
	const float MaxHealth = AbilitySystem->GetNumericAttribute(UMusicDemoAttributeSet::GetMaxHealthAttribute());
	if (Health >= MaxHealth)
	{
		return 0.f;
	}

	const FGameplayEffectSpecHandle Spec = AbilitySystem->MakeOutgoingSpec(DamageEffectClass, 1.f, AbilitySystem->MakeEffectContext());
	if (!Spec.IsValid())
	{
		return 0.f;
	}

	// The damage effect ADDS Data.Damage to Health, so a positive magnitude heals.
	// OnHealthChanged then updates the HUD and the Hurt tag, the same as for damage.
	Spec.Data->SetSetByCallerMagnitude(MusicDemoTags::Data_Damage, Amount);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());

	return AbilitySystem->GetNumericAttribute(UMusicDemoAttributeSet::GetHealthAttribute()) - Health;
}

void AMusicDemoCharacter_GAS::OnHealthChanged(const FOnAttributeChangeData& Data)
{
	// Keep the base class's CurrentHP in sync so IsDead() and the template's code keep working.
	CurrentHP = Data.NewValue;

	const float HealthPct = MaxHP > 0.f ? FMath::Clamp(CurrentHP / MaxHP, 0.f, 1.f) : 0.f;
	OnDamaged.Broadcast(HealthPct);

	const bool bDead = CurrentHP <= 0.f;
	SetMusicTag(HurtTag, !bDead && HealthPct <= HurtThreshold);

	if (bDead && !bDeathHandled)
	{
		bDeathHandled = true;
		SetMusicTag(DeadTag, true);
		Die();
	}
}

void AMusicDemoCharacter_GAS::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);
	SetMusicTag(AirborneTag, GetCharacterMovement() && GetCharacterMovement()->IsFalling());
}

void AMusicDemoCharacter_GAS::OnWeaponActivated_Implementation(AShooterWeapon* Weapon)
{
	Super::OnWeaponActivated_Implementation(Weapon);
	SetMusicTag(FindWeaponTag(Weapon), true);
}

void AMusicDemoCharacter_GAS::OnWeaponDeactivated_Implementation(AShooterWeapon* Weapon)
{
	Super::OnWeaponDeactivated_Implementation(Weapon);
	SetMusicTag(FindWeaponTag(Weapon), false);
}

void AMusicDemoCharacter_GAS::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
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
		Input->BindAction(CycleWeaponAction, ETriggerEvent::Triggered, this, &AMusicDemoCharacter_GAS::OnCycleWeaponInput);
	}
}

void AMusicDemoCharacter_GAS::OnCycleWeaponInput(const FInputActionValue& Value)
{
	const float Axis = Value.Get<float>();
	if (!FMath::IsNearlyZero(Axis))
	{
		CycleWeapon(Axis > 0.f ? 1 : -1);
	}
}

void AMusicDemoCharacter_GAS::CycleWeapon(int32 Direction)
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
