// Behavior tree task: the Cosmic Minotaur charges at his target behind his shield.

#include "BTTask_MinotaurShieldCharge.h"

#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "MinotaurAIController.h"
#include "Variant_MusicDemo/EnemyHealthComponent.h"

namespace
{
	/** Yaw toward a point, turning at most MaxStep degrees. */
	void TurnToward(ACharacter* Char, const FVector& Point, float MaxStep)
	{
		FVector To = Point - Char->GetActorLocation();
		To.Z = 0.f;
		if (To.IsNearlyZero())
		{
			return;
		}
		const float Current = Char->GetActorRotation().Yaw;
		const float Delta = FMath::FindDeltaAngleDegrees(Current, To.Rotation().Yaw);
		Char->SetActorRotation(FRotator(0.f, Current + FMath::Clamp(Delta, -MaxStep, MaxStep), 0.f));
	}

	float RadiusOf(const AActor* Actor)
	{
		const ACharacter* Char = Cast<ACharacter>(Actor);
		return (Char && Char->GetCapsuleComponent()) ? Char->GetCapsuleComponent()->GetScaledCapsuleRadius() : 50.f;
	}
}

UBTTask_MinotaurShieldCharge::UBTTask_MinotaurShieldCharge()
{
	NodeName = TEXT("Minotaur Shield Charge");
	bCreateNodeInstance = true;
	bNotifyTick = true;

	TargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTTask_MinotaurShieldCharge, TargetKey), AActor::StaticClass());
	TargetKey.SelectedKeyName = TEXT("TargetActor");

	ChargedTargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTTask_MinotaurShieldCharge, ChargedTargetKey), AActor::StaticClass());
	ChargedTargetKey.SelectedKeyName = NAME_None;
}

void UBTTask_MinotaurShieldCharge::InitializeFromAsset(UBehaviorTree& Asset)
{
	Super::InitializeFromAsset(Asset);

	if (const UBlackboardData* BBAsset = GetBlackboardAsset())
	{
		TargetKey.ResolveSelectedKey(*BBAsset);
		ChargedTargetKey.ResolveSelectedKey(*BBAsset);
	}
}

EBTNodeResult::Type UBTTask_MinotaurShieldCharge::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIC = OwnerComp.GetAIOwner();
	ACharacter* Char = AIC ? Cast<ACharacter>(AIC->GetPawn()) : nullptr;
	const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
	AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TargetKey.SelectedKeyName)) : nullptr;
	if (!Char || !IsValid(Target) || !Char->GetCharacterMovement())
	{
		return EBTNodeResult::Failed;
	}

	CachedCharacter = Char;
	CachedTarget = Target;
	bCommitted = false;

	// Wind-up: plant, shield up, face the target.
	AIC->StopMovement();
	SetGuard(Char, true);
	UAnimInstance* Anim = Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && ShieldMontage && Char->PlayAnimMontage(ShieldMontage) > 0.f)
	{
		ActiveMontage = ShieldMontage;
		const FName Section = ShieldMontage->GetSectionName(0);
		Anim->Montage_SetNextSection(Section, Section, ShieldMontage);
	}

	Phase = EMinotaurChargePhase::WindUp;
	PhaseTime = 0.f;
	PhaseDuration = WindUpTime;
	return EBTNodeResult::InProgress;
}

void UBTTask_MinotaurShieldCharge::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	ACharacter* Char = CachedCharacter.Get();
	AActor* Target = CachedTarget.Get();
	if (!Char)
	{
		Cleanup();
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	PhaseTime += DeltaSeconds;

	switch (Phase)
	{
	case EMinotaurChargePhase::WindUp:
	{
		if (!IsValid(Target))
		{
			Cleanup();
			FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
			return;
		}
		TurnToward(Char, Target->GetActorLocation(), WindUpTurnRate * DeltaSeconds);
		if (PhaseTime >= PhaseDuration)
		{
			// The opening charge counts once he actually starts running.
			if (ChargedTargetKey.IsSet())
			{
				if (UBlackboardComponent* BBComp = OwnerComp.GetBlackboardComponent())
				{
					BBComp->SetValueAsObject(ChargedTargetKey.SelectedKeyName, Target);
				}
			}
			StartCharge(Char);
		}
		break;
	}

	case EMinotaurChargePhase::Charge:
	{
		FVector ToTarget = IsValid(Target) ? Target->GetActorLocation() - Char->GetActorLocation() : FVector::ZeroVector;
		const float HeightDiff = ToTarget.Z;
		ToTarget.Z = 0.f;
		const float Distance = ToTarget.Size();
		const float Facing = Distance > KINDA_SMALL_NUMBER ? FVector::DotProduct(ToTarget / Distance, Char->GetActorForwardVector()) : 1.f;

		// Contact: the gap between the capsules is small and the target is in front.
		if (IsValid(Target) && Distance - RadiusOf(Char) - RadiusOf(Target) <= HitPadding && Facing > 0.3f
			&& FMath::Abs(HeightDiff) < Char->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 100.f)
		{
			UGameplayStatics::ApplyDamage(Target, Damage, Char->GetController(), Char, UDamageType::StaticClass());
			if (ACharacter* TargetChar = Cast<ACharacter>(Target))
			{
				const FVector Push = (ToTarget.GetSafeNormal() * 0.6f + Char->GetActorForwardVector() * 0.4f).GetSafeNormal2D();
				TargetChar->LaunchCharacter(Push * KnockbackSpeed + FVector::UpVector * KnockbackLift, true, true);
			}
			EndCharge(Char, false);
			break;
		}

		// Missed: ran past it (keep going for OverrunTime first), it's gone, or out of time.
		if (MissTime < 0.f && IsValid(Target) && Facing < 0.f && Distance > CommitDistance * 0.25f)
		{
			MissTime = PhaseTime;
			bCommitted = true;
		}
		if (!IsValid(Target) || (MissTime >= 0.f && PhaseTime - MissTime >= OverrunTime) || PhaseTime >= MaxChargeTime)
		{
			EndCharge(Char, false);
			break;
		}

		// Ran into something: lost most of his speed after getting going, or never got going.
		// Speed along his facing: sliding along a wall he hit at an angle still counts as a slam.
		const float Speed = FMath::Max(0.f, FVector::DotProduct(Char->GetVelocity().GetSafeNormal2D() * Char->GetVelocity().Size2D(), Char->GetActorForwardVector()));
		PeakSpeed = FMath::Max(PeakSpeed, Speed);
		const bool bSlammed = PeakSpeed >= ChargeSpeed * 0.7f && Speed < PeakSpeed * StallSpeedFraction;
		const bool bNeverStarted = PhaseTime >= StallCheckDelay * 2.f && PeakSpeed < ChargeSpeed * StallSpeedFraction;
		if (PhaseTime >= StallCheckDelay && (bSlammed || bNeverStarted))
		{
			EndCharge(Char, true);
			break;
		}

		if (!bCommitted)
		{
			bCommitted = Distance <= CommitDistance;
			TurnToward(Char, Target->GetActorLocation(), TurnRate * DeltaSeconds);
		}
		Char->AddMovementInput(Char->GetActorForwardVector(), 1.f, true);
		break;
	}

	case EMinotaurChargePhase::Recover:
		if (PhaseTime >= PhaseDuration)
		{
			Cleanup();
			FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		}
		break;
	}
}

void UBTTask_MinotaurShieldCharge::StartCharge(ACharacter* Char)
{
	UCharacterMovementComponent* Move = Char->GetCharacterMovement();
	SavedMaxWalkSpeed = Move->MaxWalkSpeed;
	SavedMaxAcceleration = Move->MaxAcceleration;
	bMovementChanged = true;
	Move->MaxWalkSpeed = ChargeSpeed;
	Move->MaxAcceleration = ChargeAcceleration;

	Phase = EMinotaurChargePhase::Charge;
	PhaseTime = 0.f;
	PeakSpeed = 0.f;
	MissTime = -1.f;
	PhaseDuration = MaxChargeTime;
}

void UBTTask_MinotaurShieldCharge::EndCharge(ACharacter* Char, bool bStunned)
{
	RestoreMovement(Char);
	SetGuard(Char, false);

	if (UAnimInstance* Anim = Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr)
	{
		if (ActiveMontage)
		{
			Anim->Montage_Stop(0.3f, ActiveMontage);
			ActiveMontage = nullptr;
		}
		if (bStunned && StunMontage && Char->PlayAnimMontage(StunMontage) > 0.f)
		{
			ActiveMontage = StunMontage;
		}
	}

	if (bStunned)
	{
		Char->GetCharacterMovement()->StopMovementImmediately();
	}

	Phase = EMinotaurChargePhase::Recover;
	PhaseTime = 0.f;
	PhaseDuration = bStunned ? StunTime : RecoverTime;
}

void UBTTask_MinotaurShieldCharge::SetGuard(ACharacter* Char, bool bOn) const
{
	if (UEnemyHealthComponent* Health = Char ? Char->FindComponentByClass<UEnemyHealthComponent>() : nullptr)
	{
		Health->SetGuarding(bOn);
	}
}

void UBTTask_MinotaurShieldCharge::RestoreMovement(ACharacter* Char)
{
	if (!bMovementChanged || !Char)
	{
		return;
	}
	bMovementChanged = false;

	if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
	{
		const AMinotaurAIController* AIC = Cast<AMinotaurAIController>(Char->GetController());
		Move->MaxWalkSpeed = AIC ? AIC->GetStateSpeed() : SavedMaxWalkSpeed;
		Move->MaxAcceleration = SavedMaxAcceleration;
	}
}

EBTNodeResult::Type UBTTask_MinotaurShieldCharge::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	Cleanup();
	return EBTNodeResult::Aborted;
}

void UBTTask_MinotaurShieldCharge::Cleanup()
{
	if (ACharacter* Char = CachedCharacter.Get())
	{
		RestoreMovement(Char);
		SetGuard(Char, false);
		if (ActiveMontage)
		{
			if (UAnimInstance* Anim = Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr)
			{
				Anim->Montage_Stop(0.25f, ActiveMontage);
			}
		}
	}

	ActiveMontage = nullptr;
	CachedCharacter.Reset();
	CachedTarget.Reset();
}

FString UBTTask_MinotaurShieldCharge::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s\nTarget: %s\nWind-up %.1f s, run %.0f cm/s for up to %.1f s\nHit: %.0f damage, launch %.0f cm/s\nStun %.1f s on a wall"),
		*Super::GetStaticDescription(),
		*TargetKey.SelectedKeyName.ToString(),
		WindUpTime, ChargeSpeed, MaxChargeTime, Damage, KnockbackSpeed, StunTime);
}
