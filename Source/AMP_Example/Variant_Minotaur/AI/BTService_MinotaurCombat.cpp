// Behavior tree service: keeps the Cosmic Minotaur's combat blackboard keys up to date.

#include "BTService_MinotaurCombat.h"

#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "MinotaurAIController.h"
#include "Variant_MusicDemo/EnemyHealthComponent.h"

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

	CanChargeKey.AddBoolFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_MinotaurCombat, CanChargeKey));
	CanChargeKey.SelectedKeyName = NAME_None;

	ChargedTargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_MinotaurCombat, ChargedTargetKey), AActor::StaticClass());
	ChargedTargetKey.SelectedKeyName = NAME_None;

	UnderFireKey.AddBoolFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_MinotaurCombat, UnderFireKey));
	UnderFireKey.SelectedKeyName = NAME_None;
}

void UBTService_MinotaurCombat::InitializeFromAsset(UBehaviorTree& Asset)
{
	Super::InitializeFromAsset(Asset);

	if (const UBlackboardData* BBAsset = GetBlackboardAsset())
	{
		TargetKey.ResolveSelectedKey(*BBAsset);
		InAttackRangeKey.ResolveSelectedKey(*BBAsset);
		CanChargeKey.ResolveSelectedKey(*BBAsset);
		UnderFireKey.ResolveSelectedKey(*BBAsset);
		ChargedTargetKey.ResolveSelectedKey(*BBAsset);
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
		if (CanChargeKey.IsSet())
		{
			BB->SetValueAsBool(CanChargeKey.SelectedKeyName, false);
		}
		AIC->ClearTarget(false);
		return;
	}

	FVector ToTarget = Target->GetActorLocation() - Pawn->GetActorLocation();
	const float HeightDiff = ToTarget.Z;
	ToTarget.Z = 0.f;
	const float Distance = ToTarget.Size();
	BB->SetValueAsBool(InAttackRangeKey.SelectedKeyName, Distance <= AttackRange);

	if (CanChargeKey.IsSet())
	{
		// Compare feet, not centres: the minotaur's capsule is twice the player's height.
		float FeetDiff = HeightDiff;
		const ACharacter* SelfChar = Cast<ACharacter>(Pawn);
		const ACharacter* TargetChar = Cast<ACharacter>(Target);
		if (SelfChar && TargetChar)
		{
			FeetDiff -= TargetChar->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - SelfChar->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		}

		// Until he has charged this target once, use the wider opening ranges (and the charge outranks
		// the bash and swing in the tree), so the charge reliably opens the fight.
		const bool bOpening = ChargedTargetKey.IsSet() && BB->GetValueAsObject(ChargedTargetKey.SelectedKeyName) != Target;
		// Below half health he's enraged: he charges from almost anywhere (the cooldown decorator still gates it).
		const UEnemyHealthComponent* HealthComp = Pawn->FindComponentByClass<UEnemyHealthComponent>();
		const bool bEnraged = HealthComp && HealthComp->GetMaxHealth() > 0.f && EnragedHealthFraction > 0.f
			&& HealthComp->GetHealth() <= HealthComp->GetMaxHealth() * EnragedHealthFraction;
		float MinRange = ChargeMinRange;
		float MaxRange = ChargeMaxRange;
		if (bEnraged)
		{
			MinRange = EnragedChargeMinRange;
			MaxRange = EnragedChargeMaxRange;
		}
		else if (bOpening)
		{
			MinRange = OpeningChargeMinRange;
			MaxRange = OpeningChargeMaxRange;
		}
		const bool bCanCharge = Distance >= MinRange && Distance <= MaxRange
			&& FMath::Abs(FeetDiff) <= ChargeMaxHeightDifference
			&& AIC->LineOfSightTo(Target);
		BB->SetValueAsBool(CanChargeKey.SelectedKeyName, bCanCharge);
	}

	if (UnderFireKey.IsSet())
	{
		const UEnemyHealthComponent* Health = Pawn->FindComponentByClass<UEnemyHealthComponent>();
		const UWorld* World = Pawn->GetWorld();
		const bool bUnderFire = Health && World && (World->GetTimeSeconds() - Health->GetLastDamageTime()) <= UnderFireWindow;
		BB->SetValueAsBool(UnderFireKey.SelectedKeyName, bUnderFire);
	}
}

FString UBTService_MinotaurCombat::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s\nTarget: %s -> %s (range %.0f cm)"),
		*Super::GetStaticDescription(),
		*TargetKey.SelectedKeyName.ToString(),
		*InAttackRangeKey.SelectedKeyName.ToString(),
		AttackRange);
}
