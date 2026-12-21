// Behavior tree task + decorator: the Cosmic Minotaur's "spotted you" taunt.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTDecorator.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_MinotaurTaunt.generated.h"

class ACharacter;
class UAnimMontage;

/**
 *  Plays part of a taunt montage (from StartTime, for Duration) while turning to face the target, then blends out.
 *  Writes the target and the time into TauntedTargetKey / TauntTimeKey as soon as it starts, so
 *  `Minotaur Taunt Ready` won't pick it again for the same target.
 */
UCLASS(meta = (DisplayName = "Minotaur Taunt"))
class AMP_EXAMPLE_API UBTTask_MinotaurTaunt : public UBTTaskNode
{
	GENERATED_BODY()

public:

	UBTTask_MinotaurTaunt();

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual void InitializeFromAsset(UBehaviorTree& Asset) override;
	virtual FString GetStaticDescription() const override;

protected:

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TargetKey;

	/** Object key: who was last taunted. */
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TauntedTargetKey;

	/** Float key: game time of the last taunt. */
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TauntTimeKey;

	UPROPERTY(EditAnywhere, Category = "Taunt")
	TObjectPtr<UAnimMontage> TauntMontage;

	/** Where in the montage to start, in montage seconds. */
	UPROPERTY(EditAnywhere, Category = "Taunt", meta = (ClampMin = "0", Units = "s"))
	float StartTime = 0.f;

	/** How long to play before blending out (real seconds). */
	UPROPERTY(EditAnywhere, Category = "Taunt", meta = (ClampMin = "0.1", Units = "s"))
	float Duration = 2.f;

	UPROPERTY(EditAnywhere, Category = "Taunt", meta = (ClampMin = "0.1"))
	float PlayRate = 1.f;

	UPROPERTY(EditAnywhere, Category = "Taunt", meta = (ClampMin = "0", Units = "s"))
	float BlendOutTime = 0.3f;

	/** Turn speed toward the target while taunting. */
	UPROPERTY(EditAnywhere, Category = "Taunt", meta = (ClampMin = "0", Units = "deg"))
	float TurnRate = 180.f;

private:

	void Cleanup();

	TWeakObjectPtr<ACharacter> CachedCharacter;
	TWeakObjectPtr<AActor> CachedTarget;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;

	float Elapsed = 0.f;
};

/**
 *  True when the target is new (not the one in TauntedTargetKey) or the last taunt was more than RetauntDelay
 *  ago, and the target is between MinDistance and MaxDistance away.
 */
UCLASS(meta = (DisplayName = "Minotaur Taunt Ready"))
class AMP_EXAMPLE_API UBTDecorator_MinotaurTauntReady : public UBTDecorator
{
	GENERATED_BODY()

public:

	UBTDecorator_MinotaurTauntReady();

	virtual void InitializeFromAsset(UBehaviorTree& Asset) override;
	virtual FString GetStaticDescription() const override;

protected:

	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TargetKey;

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TauntedTargetKey;

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TauntTimeKey;

	/** Taunt the same target again after this long. */
	UPROPERTY(EditAnywhere, Category = "Taunt", meta = (ClampMin = "0", Units = "s"))
	float RetauntDelay = 45.f;

	/** Don't taunt a target closer than this (fight instead). */
	UPROPERTY(EditAnywhere, Category = "Taunt", meta = (ClampMin = "0", Units = "cm"))
	float MinDistance = 600.f;

	UPROPERTY(EditAnywhere, Category = "Taunt", meta = (ClampMin = "0", Units = "cm"))
	float MaxDistance = 3000.f;
};
