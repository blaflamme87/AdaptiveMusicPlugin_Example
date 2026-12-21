// Behavior tree task: the Cosmic Minotaur swings at its target.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_MinotaurMeleeAttack.generated.h"

class ACharacter;
class UAnimMontage;
class UBehaviorTreeComponent;

/**
 *  Faces the target, plays one of the attack montages and finishes when it ends.
 *  Part-way through the swing it applies damage if the target is still in reach and in front: at the montage's
 *  Minotaur Melee Hit notify (which can also add knockback), or at HitTimeFraction if it has none.
 */
UCLASS(meta = (DisplayName = "Minotaur Melee Attack"))
class AMP_EXAMPLE_API UBTTask_MinotaurMeleeAttack : public UBTTaskNode
{
	GENERATED_BODY()

public:

	UBTTask_MinotaurMeleeAttack();

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void InitializeFromAsset(UBehaviorTree& Asset) override;
	virtual FString GetStaticDescription() const override;

protected:

	/** Actor to attack. */
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TargetKey;

	/** Montages to choose from. */
	UPROPERTY(EditAnywhere, Category = "Attack")
	TArray<TObjectPtr<UAnimMontage>> AttackMontages;

	/** Play the montages in order (a combo) instead of picking one at random. */
	UPROPERTY(EditAnywhere, Category = "Attack")
	bool bPlayInOrder = true;

	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0.1"))
	float PlayRate = 1.f;

	UPROPERTY(EditAnywhere, Category = "Attack|Damage", meta = (ClampMin = "0"))
	float Damage = 20.f;

	/** How far the swing reaches, center to center, ignoring height. */
	UPROPERTY(EditAnywhere, Category = "Attack|Damage", meta = (ClampMin = "0"))
	float HitRange = 360.f;

	/** When in the montage the hit lands, as a fraction of its length. Ignored if the montage has a Minotaur Melee Hit notify. */
	UPROPERTY(EditAnywhere, Category = "Attack|Damage", meta = (ClampMin = "0", ClampMax = "1"))
	float HitTimeFraction = 0.45f;

private:

	UFUNCTION()
	void HandleMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	void ApplyHit();
	void Cleanup();

	TWeakObjectPtr<UBehaviorTreeComponent> CachedOwnerComp;
	TWeakObjectPtr<ACharacter> CachedCharacter;
	TWeakObjectPtr<AActor> CachedTarget;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;

	FTimerHandle HitTimer;
	int32 NextMontageIndex = 0;
};
