// Enemy reactions: holds still during full-body montages and staggers (directional hit-react clip) on heavy damage.

#include "EnemyReactionComponent.h"

#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EnemyHealthComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UEnemyReactionComponent::UEnemyReactionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	FullBodySlots.Add(TEXT("DefaultSlot"));
}

void UEnemyReactionComponent::BeginPlay()
{
	Super::BeginPlay();

	OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter.IsValid())
	{
		return;
	}

	OwnerCharacter->OnTakeAnyDamage.AddDynamic(this, &UEnemyReactionComponent::HandleTakeAnyDamage);

	if (UAnimInstance* Anim = OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr)
	{
		BoundAnim = Anim;
		Anim->OnMontageStarted.AddDynamic(this, &UEnemyReactionComponent::HandleMontageStarted);
		// Unlock as soon as a montage starts blending out (stopped, interrupted or finishing), so the next move isn't stuck.
		Anim->OnMontageBlendingOut.AddDynamic(this, &UEnemyReactionComponent::HandleMontageEnded);
	}
}

void UEnemyReactionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UAnimInstance* Anim = BoundAnim.Get())
	{
		Anim->OnMontageStarted.RemoveDynamic(this, &UEnemyReactionComponent::HandleMontageStarted);
		Anim->OnMontageBlendingOut.RemoveDynamic(this, &UEnemyReactionComponent::HandleMontageEnded);
	}
	Super::EndPlay(EndPlayReason);
}

bool UEnemyReactionComponent::IsFullBody(const UAnimMontage* Montage) const
{
	if (!Montage)
	{
		return false;
	}
	for (const FSlotAnimationTrack& Track : Montage->SlotAnimTracks)
	{
		if (FullBodySlots.Contains(Track.SlotName))
		{
			return true;
		}
	}
	return false;
}

bool UEnemyReactionComponent::IsDeadOrGuarding() const
{
	const UEnemyHealthComponent* Health = GetOwner() ? GetOwner()->FindComponentByClass<UEnemyHealthComponent>() : nullptr;
	return Health && (Health->IsDead() || Health->IsGuarding());
}

void UEnemyReactionComponent::HandleMontageStarted(UAnimMontage* Montage)
{
	if (bLockMovementDuringFullBodyMontages && IsFullBody(Montage))
	{
		LockingMontages.AddUnique(Montage);
		UpdateMovementLock();
	}
}

void UEnemyReactionComponent::HandleMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	// Restarting the same montage blends the old instance out first, then OnMontageStarted adds it back.
	if (LockingMontages.Contains(Montage))
	{
		LockingMontages.Remove(Montage);
		UpdateMovementLock();
	}
}

void UEnemyReactionComponent::UpdateMovementLock()
{
	ACharacter* Char = OwnerCharacter.Get();
	UCharacterMovementComponent* Move = Char ? Char->GetCharacterMovement() : nullptr;
	if (!Move)
	{
		return;
	}

	const UEnemyHealthComponent* Health = Char->FindComponentByClass<UEnemyHealthComponent>();
	if (Health && Health->IsDead())
	{
		// Death owns movement from here on.
		LockingMontages.Reset();
		bMovementLocked = false;
		return;
	}

	const bool bWantLock = LockingMontages.Num() > 0;
	if (bWantLock && !bMovementLocked)
	{
		if (Move->IsMovingOnGround())
		{
			if (AAIController* AIC = Cast<AAIController>(Char->GetController()))
			{
				AIC->StopMovement();
			}
			Move->StopMovementImmediately();
			Move->SetMovementMode(MOVE_None);
			bMovementLocked = true;
		}
	}
	else if (!bWantLock && bMovementLocked)
	{
		Move->SetMovementMode(MOVE_Walking);
		bMovementLocked = false;
	}
}

void UEnemyReactionComponent::HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	const UWorld* World = GetWorld();
	if (!World || Damage <= 0.f || IsDeadOrGuarding())
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	if (Now - LastHitTime > StaggerWindow)
	{
		AccumulatedDamage = 0.f;
	}
	LastHitTime = Now;
	AccumulatedDamage += Damage;

	if (AccumulatedDamage < StaggerDamage || Now - LastStaggerTime < StaggerCooldown)
	{
		return;
	}

	const AActor* Source = DamageCauser ? DamageCauser : (InstigatedBy ? InstigatedBy->GetPawn() : nullptr);
	if (Source && PlayStagger(Source->GetActorLocation()))
	{
		AccumulatedDamage = 0.f;
		LastStaggerTime = Now;
	}
}

bool UEnemyReactionComponent::PlayStagger(const FVector& HitFrom)
{
	ACharacter* Char = OwnerCharacter.Get();
	if (!Char || IsDeadOrGuarding())
	{
		return false;
	}

	FVector ToHit = HitFrom - Char->GetActorLocation();
	ToHit.Z = 0.f;
	if (!ToHit.Normalize())
	{
		ToHit = Char->GetActorForwardVector();
	}

	const float Forward = FVector::DotProduct(ToHit, Char->GetActorForwardVector());
	const float Right = FVector::DotProduct(ToHit, Char->GetActorRightVector());

	UAnimMontage* Montage;
	if (FMath::Abs(Forward) >= FMath::Abs(Right))
	{
		Montage = Forward >= 0.f ? HitReactFront : HitReactBack;
	}
	else
	{
		Montage = Right >= 0.f ? HitReactRight : HitReactLeft;
	}

	return Montage && Char->PlayAnimMontage(Montage, StaggerPlayRate) > 0.f;
}
