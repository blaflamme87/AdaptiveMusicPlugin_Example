// Behavior tree service: keeps the Cosmic Minotaur's combat blackboard keys up to date.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BTService_MinotaurCombat.generated.h"

/**
 *  While the attack branch is active: drops the target if it is gone, and writes whether
 *  it is close enough to swing at into a bool key.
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
};
