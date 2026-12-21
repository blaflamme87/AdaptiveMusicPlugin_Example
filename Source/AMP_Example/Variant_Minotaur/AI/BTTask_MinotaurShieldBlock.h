// Behavior tree task: the Cosmic Minotaur raises his shield and advances behind it.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_MinotaurShieldBlock.generated.h"

class ACharacter;
class UAnimMontage;

/**
 *  Shield up: loops BlockMontage on the upper body, turns on the EnemyHealthComponent guard (frontal hits mostly
 *  blocked) and walks toward the target at MoveSpeed. Succeeds after a random duration or once the target is
 *  within StopDistance; aborting (e.g. when the target comes into swing reach) lowers the shield too.
 *  Put it on an UnderFire blackboard decorator plus a Cooldown, so he blocks when shot and then drops his guard.
 */
UCLASS(meta = (DisplayName = "Minotaur Shield Block"))
class AMP_EXAMPLE_API UBTTask_MinotaurShieldBlock : public UBTTaskNode
{
	GENERATED_BODY()

public:

	UBTTask_MinotaurShieldBlock();

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual void InitializeFromAsset(UBehaviorTree& Asset) override;
	virtual FString GetStaticDescription() const override;

protected:

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TargetKey;

	/** Looping shield-up pose. Its first section is looped until the block ends. Use an upper-body slot so he can walk. */
	UPROPERTY(EditAnywhere, Category = "Block")
	TObjectPtr<UAnimMontage> BlockMontage;

	UPROPERTY(EditAnywhere, Category = "Block", meta = (ClampMin = "0", Units = "s"))
	float MinDuration = 2.f;

	UPROPERTY(EditAnywhere, Category = "Block", meta = (ClampMin = "0", Units = "s"))
	float MaxDuration = 3.5f;

	/** Walk speed while behind the shield. */
	UPROPERTY(EditAnywhere, Category = "Block", meta = (ClampMin = "0", Units = "cm/s"))
	float MoveSpeed = 380.f;

	/** Stops advancing (and ends the block) this close to the target, center to center. */
	UPROPERTY(EditAnywhere, Category = "Block", meta = (ClampMin = "0", Units = "cm"))
	float StopDistance = 300.f;

	UPROPERTY(EditAnywhere, Category = "Block", meta = (ClampMin = "0", Units = "s"))
	float BlendOutTime = 0.25f;

private:

	void Cleanup(bool bStopMovement);

	TWeakObjectPtr<ACharacter> CachedCharacter;
	TWeakObjectPtr<AActor> CachedTarget;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;

	float Elapsed = 0.f;
	float Duration = 0.f;
};
