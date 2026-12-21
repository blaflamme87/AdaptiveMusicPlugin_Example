// Behavior tree task: the Cosmic Minotaur charges at his target behind his shield.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_MinotaurShieldCharge.generated.h"

class ACharacter;
class UAnimMontage;

UENUM()
enum class EMinotaurChargePhase : uint8
{
	WindUp,
	Charge,
	Recover
};

/**
 *  Shield charge, in three phases:
 *  1. Wind-up: stands still, shield up (guarding), turning to face the target. This is the player's warning.
 *  2. Charge: runs straight ahead at ChargeSpeed, still guarding, steering toward the target at TurnRate until it is
 *     within CommitDistance, then goes straight. Reaching the target deals Damage and launches it.
 *     Running into something (speed stalls) stuns him for StunTime with his guard down. A miss (target behind him)
 *     or MaxChargeTime ends the charge.
 *  3. Recover: shield down, brakes, short pause (or the stun).
 *  Gate it with a CanCharge blackboard decorator (set by Minotaur Combat Update) and a Cooldown.
 */
UCLASS(meta = (DisplayName = "Minotaur Shield Charge"))
class AMP_EXAMPLE_API UBTTask_MinotaurShieldCharge : public UBTTaskNode
{
	GENERATED_BODY()

public:

	UBTTask_MinotaurShieldCharge();

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual void InitializeFromAsset(UBehaviorTree& Asset) override;
	virtual FString GetStaticDescription() const override;

protected:

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TargetKey;

	/** Object key: set to the target when the run starts, so the combat service knows the opening charge has happened. None = not written. */
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector ChargedTargetKey;

	/** Shield-up pose held through the wind-up and the run (first section looped; upper-body slot). */
	UPROPERTY(EditAnywhere, Category = "Charge|Animation")
	TObjectPtr<UAnimMontage> ShieldMontage;

	/** Played when he slams into something. */
	UPROPERTY(EditAnywhere, Category = "Charge|Animation")
	TObjectPtr<UAnimMontage> StunMontage;

	UPROPERTY(EditAnywhere, Category = "Charge", meta = (ClampMin = "0", Units = "s"))
	float WindUpTime = 0.6f;

	/** Turn speed while winding up. */
	UPROPERTY(EditAnywhere, Category = "Charge", meta = (ClampMin = "0", Units = "deg"))
	float WindUpTurnRate = 360.f;

	UPROPERTY(EditAnywhere, Category = "Charge", meta = (ClampMin = "0", Units = "cm/s"))
	float ChargeSpeed = 1500.f;

	UPROPERTY(EditAnywhere, Category = "Charge", meta = (ClampMin = "0"))
	float ChargeAcceleration = 5000.f;

	/** Steering toward the target during the run, in degrees per second. */
	UPROPERTY(EditAnywhere, Category = "Charge", meta = (ClampMin = "0", Units = "deg"))
	float TurnRate = 45.f;

	/** Stops steering this close to the target, so a late sidestep dodges the charge. */
	UPROPERTY(EditAnywhere, Category = "Charge", meta = (ClampMin = "0", Units = "cm"))
	float CommitDistance = 600.f;

	UPROPERTY(EditAnywhere, Category = "Charge", meta = (ClampMin = "0", Units = "s"))
	float MaxChargeTime = 2.f;

	/** After running past the target he keeps going this long before braking, so a dodge can send him into a wall. */
	UPROPERTY(EditAnywhere, Category = "Charge", meta = (ClampMin = "0", Units = "s"))
	float OverrunTime = 0.8f;

	UPROPERTY(EditAnywhere, Category = "Charge|Hit", meta = (ClampMin = "0"))
	float Damage = 35.f;

	/** Hit when the gap between the two capsules is under this. */
	UPROPERTY(EditAnywhere, Category = "Charge|Hit", meta = (ClampMin = "0", Units = "cm"))
	float HitPadding = 70.f;

	UPROPERTY(EditAnywhere, Category = "Charge|Hit", meta = (ClampMin = "0", Units = "cm/s"))
	float KnockbackSpeed = 2200.f;

	UPROPERTY(EditAnywhere, Category = "Charge|Hit", meta = (ClampMin = "0", Units = "cm/s"))
	float KnockbackLift = 650.f;

	/** Pause after the charge ends (hit or miss). */
	UPROPERTY(EditAnywhere, Category = "Charge|Recover", meta = (ClampMin = "0", Units = "s"))
	float RecoverTime = 0.7f;

	/** Slowing below StallSpeedFraction of his peak speed (once he's past 70% of ChargeSpeed) means he hit something.
	 *  Still under StallSpeedFraction of ChargeSpeed after twice this long also counts (he ran into something right away). */
	UPROPERTY(EditAnywhere, Category = "Charge|Recover", meta = (ClampMin = "0", Units = "s"))
	float StallCheckDelay = 0.35f;

	UPROPERTY(EditAnywhere, Category = "Charge|Recover", meta = (ClampMin = "0", ClampMax = "1"))
	float StallSpeedFraction = 0.35f;

	/** Stunned (guard down) this long after slamming into something. */
	UPROPERTY(EditAnywhere, Category = "Charge|Recover", meta = (ClampMin = "0", Units = "s"))
	float StunTime = 1.8f;

private:

	void StartCharge(ACharacter* Char);
	void EndCharge(ACharacter* Char, bool bStunned);
	void SetGuard(ACharacter* Char, bool bOn) const;
	void RestoreMovement(ACharacter* Char);
	void Cleanup();

	TWeakObjectPtr<ACharacter> CachedCharacter;
	TWeakObjectPtr<AActor> CachedTarget;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;

	EMinotaurChargePhase Phase = EMinotaurChargePhase::WindUp;
	float PhaseTime = 0.f;
	float PhaseDuration = 0.f;
	bool bCommitted = false;
	bool bMovementChanged = false;
	float SavedMaxWalkSpeed = 0.f;
	float SavedMaxAcceleration = 0.f;
	float PeakSpeed = 0.f;
	float MissTime = -1.f;
};
