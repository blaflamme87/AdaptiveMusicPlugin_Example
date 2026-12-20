// Behavior tree task: switches the Cosmic Minotaur's AI state.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "MinotaurAIController.h"
#include "BTTask_MinotaurSetAIState.generated.h"

/**
 *  Sets the AI state through the controller, so the blackboard key and movement speed change together.
 *  Used to end an investigation and go back to patrolling.
 */
UCLASS(meta = (DisplayName = "Minotaur Set AI State"))
class AMP_EXAMPLE_API UBTTask_MinotaurSetAIState : public UBTTaskNode
{
	GENERATED_BODY()

public:

	UBTTask_MinotaurSetAIState();

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual FString GetStaticDescription() const override;

protected:

	UPROPERTY(EditAnywhere, Category = "AI")
	EMinotaurAIState NewState = EMinotaurAIState::Patrol;

	/** Also drop the current target (ignored when switching to Attack). */
	UPROPERTY(EditAnywhere, Category = "AI")
	bool bClearTarget = true;
};
