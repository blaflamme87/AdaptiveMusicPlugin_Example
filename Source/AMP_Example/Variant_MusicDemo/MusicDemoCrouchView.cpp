// Music demo: lowers the first-person view while crouched.

#include "MusicDemoCrouchView.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

void FMusicDemoCrouchView::Tick(const ACharacter& Character, USceneComponent* Arms, float DeltaSeconds)
{
	if (!Arms)
	{
		return;
	}
	if (!bHaveStandingLocation)
	{
		StandingLocation = Arms->GetRelativeLocation();
		bHaveStandingLocation = true;
	}

	// Target drop = standing half height - crouched half height (world cm), converted to the arms' parent space.
	float Target = 0.0f;
	const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
	const ACharacter* Defaults = Character.GetClass()->GetDefaultObject<ACharacter>();
	if (Character.bIsCrouched && Movement && Defaults && Defaults->GetCapsuleComponent())
	{
		const float CapsuleScale = Character.GetCapsuleComponent()->GetComponentScale().Z;
		const float WorldDrop = (Defaults->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() - Movement->GetCrouchedHalfHeight()) * CapsuleScale;
		const USceneComponent* Parent = Arms->GetAttachParent();
		const float ParentScale = Parent ? FMath::Max(Parent->GetComponentScale().Z, UE_KINDA_SMALL_NUMBER) : 1.0f;
		Target = -WorldDrop / ParentScale;
	}

	if (FMath::IsNearlyEqual(Offset, Target, 0.05f))
	{
		if (Offset == Target)
		{
			return;
		}
		Offset = Target;
	}
	else
	{
		Offset = FMath::FInterpTo(Offset, Target, DeltaSeconds, InterpSpeed);
	}
	Arms->SetRelativeLocation(StandingLocation + FVector(0.0f, 0.0f, Offset));
}
