// Behavior tree service: keeps the Cosmic Minotaur's combat blackboard keys up to date.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BTService_MinotaurCombat.generated.h"

/**
 *  While the attack branch is active: drops the target if it is gone, and writes whether
 *  it is close enough to swing at into a bool key.
 *  Optional keys (leave them on None to skip): CanCharge (target in charge range, in sight, roughly level)
 *  and UnderFire (the pawn's EnemyHealthComponent took a hit in the last UnderFireWindow seconds).
 */
UCLASS(meta = (DisplayName = "Minotaur Combat Update"))
class AMP_EXAMPLE_API UBTService_MinotaurCombat : public UBTService
{
	GENERATED_BODY()

public:

	UBTService_MinotaurCombat();

	virtual void InitializeFromAsset(UBehaviorTree& Asset) override;
	virtual FString GetStaticDescription() const override;

protected:

	virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TargetKey;

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector InAttackRangeKey;

	/** Distance, center to center ignoring height, at which the minotaur starts swinging. */
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0"))
	float AttackRange = 300.f;

	/** Bool key: true while a shield charge is possible. None = not written. */
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector CanChargeKey;

	/** Object key the charge task writes when it charges a target. While it isn't the current target,
	 *  the opening-charge ranges below are used instead, so his first charge on each target isn't missed. None = off. */
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector ChargedTargetKey;

	/** Bool key: true while being shot. None = not written. */
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector UnderFireKey;

	/** Closest distance (center to center, ignoring height) a charge starts from. */
	UPROPERTY(EditAnywhere, Category = "Combat|Charge", meta = (ClampMin = "0"))
	float ChargeMinRange = 700.f;

	/** Farthest distance a charge starts from. */
	UPROPERTY(EditAnywhere, Category = "Combat|Charge", meta = (ClampMin = "0"))
	float ChargeMaxRange = 1800.f;

	/** Opening charge (first charge on a target): closest distance it starts from. */
	UPROPERTY(EditAnywhere, Category = "Combat|Charge", meta = (ClampMin = "0"))
	float OpeningChargeMinRange = 350.f;

	/** Opening charge: farthest distance it starts from. */
	UPROPERTY(EditAnywhere, Category = "Combat|Charge", meta = (ClampMin = "0"))
	float OpeningChargeMaxRange = 2500.f;

	/** Enraged: at or below this fraction of his max health, he charges from any distance of at least
	 *  EnragedChargeMinRange (up to EnragedChargeMaxRange). The tree's charge cooldown still applies. 0 = off. */
	UPROPERTY(EditAnywhere, Category = "Combat|Charge", meta = (ClampMin = "0", ClampMax = "1"))
	float EnragedHealthFraction = 0.5f;

	/** Enraged: closest distance a charge starts from. */
	UPROPERTY(EditAnywhere, Category = "Combat|Charge", meta = (ClampMin = "0"))
	float EnragedChargeMinRange = 400.f;

	/** Enraged: farthest distance a charge starts from (line of sight is still required). */
	UPROPERTY(EditAnywhere, Category = "Combat|Charge", meta = (ClampMin = "0"))
	float EnragedChargeMaxRange = 4000.f;

	/** No charge if the target's feet are more than this above or below his. */
	UPROPERTY(EditAnywhere, Category = "Combat|Charge", meta = (ClampMin = "0"))
	float ChargeMaxHeightDifference = 150.f;

	/** UnderFire stays true this long after the last hit. */
	UPROPERTY(EditAnywhere, Category = "Combat|Block", meta = (ClampMin = "0", Units = "s"))
	float UnderFireWindow = 0.8f;
};
