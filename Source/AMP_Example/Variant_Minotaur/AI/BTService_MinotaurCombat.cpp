// Behavior tree service: keeps the Cosmic Minotaur's combat blackboard keys up to date.

#include "BTService_MinotaurCombat.h"

#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "MinotaurAIController.h"

UBTService_MinotaurCombat::UBTService_MinotaurCombat()
{
	NodeName = TEXT("Minotaur Combat Update");
	Interval = 0.2f;
	RandomDeviation = 0.05f;

	// Refresh InAttackRange as soon as the Attack branch activates, so a stale "true"
	// from an earlier fight can't trigger a swing at empty air before the first tick.
	bCallTickOnSearchStart = true;

	TargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_MinotaurCombat, TargetKey), AActor::StaticClass());
	TargetKey.SelectedKeyName = TEXT("TargetActor");

	InAttackRangeKey.AddBoolFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_MinotaurCombat, InAttackRangeKey));
	InAttackRangeKey.SelectedKeyName = TEXT("InAttackRange");
}

void UBTService_MinotaurCombat::InitializeFromAsset(UBehaviorTree& Asset)
{
	Super::InitializeFromAsset(Asset);

	if (const UBlackboardData* BBAsset = GetBlackboardAsset())
	{
		TargetKey.ResolveSelectedKey(*BBAsset);
		InAttackRangeKey.ResolveSelectedKey(*BBAsset);
	}
}

void UBTService_MinotaurCombat::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);

	UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
	AMinotaurAIController* AIC = Cast<AMinotaurAIController>(OwnerComp.GetAIOwner());
	const APawn* Pawn = AIC ? AIC->GetPawn() : nullptr;
	if (!BB || !AIC || !Pawn)
	{
		return;
	}

	const AActor* Target = Cast<AActor>(BB->GetValueAsObject(TargetKey.SelectedKeyName));
	if (!AIC->IsValidTarget(Target))
	{
		// Target died, was destroyed or stopped being player-controlled.
		BB->SetValueAsBool(InAttackRangeKey.SelectedKeyName, false);
		AIC->ClearTarget(false);
		return;
	}

	FVector ToTarget = Target->GetActorLocation() - Pawn->GetActorLocation();
	ToTarget.Z = 0.f;
	BB->SetValueAsBool(InAttackRangeKey.SelectedKeyName, ToTarget.Size() <= AttackRange);
}

FString UBTService_MinotaurCombat::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s\nTarget: %s -> %s (range %.0f cm)"),
		*Super::GetStaticDescription(),
		*TargetKey.SelectedKeyName.ToString(),
		*InAttackRangeKey.SelectedKeyName.ToString(),
		AttackRange);
}
