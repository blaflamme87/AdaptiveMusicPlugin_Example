// Behavior tree task: switches the Cosmic Minotaur's AI state.

#include "BTTask_MinotaurSetAIState.h"

#include "BehaviorTree/BehaviorTreeComponent.h"

UBTTask_MinotaurSetAIState::UBTTask_MinotaurSetAIState()
{
	NodeName = TEXT("Minotaur Set AI State");
}

EBTNodeResult::Type UBTTask_MinotaurSetAIState::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AMinotaurAIController* AIC = Cast<AMinotaurAIController>(OwnerComp.GetAIOwner());
	if (!AIC)
	{
		return EBTNodeResult::Failed;
	}

	if (bClearTarget && NewState != EMinotaurAIState::Attack)
	{
		AIC->ClearTarget(NewState == EMinotaurAIState::Investigate);
	}
	else
	{
		AIC->SetAIState(NewState);
	}

	return EBTNodeResult::Succeeded;
}

FString UBTTask_MinotaurSetAIState::GetStaticDescription() const
{
	const UEnum* StateEnum = StaticEnum<EMinotaurAIState>();
	return FString::Printf(TEXT("Set state: %s%s"),
		*StateEnum->GetDisplayNameTextByValue(static_cast<int64>(NewState)).ToString(),
		(bClearTarget && NewState != EMinotaurAIState::Attack) ? TEXT(" (clear target)") : TEXT(""));
}
