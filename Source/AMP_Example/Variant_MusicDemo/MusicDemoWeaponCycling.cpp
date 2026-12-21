// Music demo: weapon cycling shared by both music demo characters.

#include "MusicDemoWeaponCycling.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "ShooterWeapon.h"

AShooterWeapon* MusicDemoWeaponCycling::GetCycleTarget(const TArray<AShooterWeapon*>& OwnedWeapons, AShooterWeapon* Current, int32 Direction)
{
	if (OwnedWeapons.Num() == 0 || Direction == 0)
	{
		return Current;
	}

	// Slot 0 = unarmed, slot i+1 = OwnedWeapons[i].
	const int32 NumSlots = OwnedWeapons.Num() + 1;
	const int32 CurrentSlot = Current ? OwnedWeapons.Find(Current) + 1 : 0;
	const int32 Step = Direction > 0 ? 1 : -1;
	const int32 NewSlot = ((CurrentSlot + Step) % NumSlots + NumSlots) % NumSlots;

	return NewSlot == 0 ? nullptr : OwnedWeapons[NewSlot - 1];
}

void MusicDemoWeaponCycling::RestoreDefaultAnimClasses(ACharacter* Character, USkeletalMeshComponent* FirstPersonMesh)
{
	if (!Character)
	{
		return;
	}

	// Blueprint overrides of inherited components live on the class default object's subobjects.
	ACharacter* Defaults = Character->GetClass()->GetDefaultObject<ACharacter>();

	if (USkeletalMeshComponent* Mesh = Character->GetMesh())
	{
		Mesh->SetAnimInstanceClass(Defaults->GetMesh() ? Defaults->GetMesh()->GetAnimClass() : nullptr);
	}

	if (FirstPersonMesh)
	{
		// Find the matching first person mesh on the defaults by name.
		USkeletalMeshComponent* DefaultFP = Cast<USkeletalMeshComponent>(
			Defaults->GetDefaultSubobjectByName(FirstPersonMesh->GetFName()));
		FirstPersonMesh->SetAnimInstanceClass(DefaultFP ? DefaultFP->GetAnimClass() : nullptr);
	}
}
