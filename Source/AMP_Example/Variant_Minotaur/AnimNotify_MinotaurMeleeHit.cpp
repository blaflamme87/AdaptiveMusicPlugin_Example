// Anim notify that marks the frame a melee swing or shield bash connects.

#include "AnimNotify_MinotaurMeleeHit.h"

#include "Animation/AnimMontage.h"

FString UAnimNotify_MinotaurMeleeHit::GetNotifyName_Implementation() const
{
	return KnockbackSpeed > 0.f ? TEXT("Melee Hit (knockback)") : TEXT("Melee Hit");
}

const UAnimNotify_MinotaurMeleeHit* UAnimNotify_MinotaurMeleeHit::FindInMontage(const UAnimMontage* Montage, float& OutTime)
{
	OutTime = -1.f;
	if (!Montage)
	{
		return nullptr;
	}

	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		if (const UAnimNotify_MinotaurMeleeHit* Hit = Cast<UAnimNotify_MinotaurMeleeHit>(Event.Notify))
		{
			OutTime = Event.GetTime();
			return Hit;
		}
	}
	return nullptr;
}
