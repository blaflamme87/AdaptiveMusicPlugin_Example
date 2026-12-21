// Behavior tree task: the Cosmic Minotaur raises his shield and advances behind it.

#include "BTTask_MinotaurShieldBlock.h"

#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MinotaurAIController.h"
#include "Variant_MusicDemo/EnemyHealthComponent.h"

UBTTask_MinotaurShieldBlock::UBTTask_MinotaurShieldBlock()
{
	NodeName = TEXT("Minotaur Shield Block");
	bCreateNodeInstance = true;
	bNotifyTick = true;

	TargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTTask_MinotaurShieldBlock, TargetKey), AActor::StaticClass());
	TargetKey.SelectedKeyName = TEXT("TargetActor");
}

void UBTTask_MinotaurShieldBlock::InitializeFromAsset(UBehaviorTree& Asset)
{
	Super::InitializeFromAsset(Asset);

	if (const UBlackboardData* BBAsset = GetBlackboardAsset())
	{
		TargetKey.ResolveSelectedKey(*BBAsset);
	}
}

EBTNodeResult::Type UBTTask_MinotaurShieldBlock::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIC = OwnerComp.GetAIOwner();
	ACharacter* Char = AIC ? Cast<ACharacter>(AIC->GetPawn()) : nullptr;
	const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
	AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TargetKey.SelectedKeyName)) : nullptr;
	if (!Char || !IsValid(Target))
	{
		return EBTNodeResult::Failed;
	}

	CachedCharacter = Char;
	CachedTarget = Target;
	Elapsed = 0.f;
	Duration = FMath::FRandRange(MinDuration, FMath::Max(MinDuration, MaxDuration));

	// Shield up, looping the montage's first section.
	UAnimInstance* Anim = Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && BlockMontage && Char->PlayAnimMontage(BlockMontage) > 0.f)
	{
		ActiveMontage = BlockMontage;
		const FName Section = BlockMontage->GetSectionName(0);
		Anim->Montage_SetNextSection(Section, Section, BlockMontage);
	}

	if (UEnemyHealthComponent* Health = Char->FindComponentByClass<UEnemyHealthComponent>())
	{
		Health->SetGuarding(true);
	}

	if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
	{
		Move->MaxWalkSpeed = MoveSpeed;
	}
	AIC->MoveToActor(Target, StopDistance * 0.8f, true, true, false);

	return EBTNodeResult::InProgress;
}

void UBTTask_MinotaurShieldBlock::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	ACharacter* Char = CachedCharacter.Get();
	AActor* Target = CachedTarget.Get();
	if (!Char || !IsValid(Target))
	{
		Cleanup(true);
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	Elapsed += DeltaSeconds;
	const float Distance = FVector::Dist2D(Char->GetActorLocation(), Target->GetActorLocation());
	if (Elapsed >= Duration || Distance <= StopDistance)
	{
		Cleanup(true);
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}

EBTNodeResult::Type UBTTask_MinotaurShieldBlock::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	Cleanup(true);
	return EBTNodeResult::Aborted;
}

void UBTTask_MinotaurShieldBlock::Cleanup(bool bStopMovement)
{
	if (ACharacter* Char = CachedCharacter.Get())
	{
		if (ActiveMontage)
		{
			if (UAnimInstance* Anim = Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr)
			{
				Anim->Montage_Stop(BlendOutTime, ActiveMontage);
			}
		}

		if (UEnemyHealthComponent* Health = Char->FindComponentByClass<UEnemyHealthComponent>())
		{
			Health->SetGuarding(false);
		}

		AMinotaurAIController* MinoAIC = Cast<AMinotaurAIController>(Char->GetController());
		if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			Move->MaxWalkSpeed = MinoAIC ? MinoAIC->GetStateSpeed() : Move->MaxWalkSpeed;
		}
		if (bStopMovement)
		{
			if (AAIController* AIC = Cast<AAIController>(Char->GetController()))
			{
				AIC->StopMovement();
			}
		}
	}

	ActiveMontage = nullptr;
	CachedCharacter.Reset();
	CachedTarget.Reset();
}

FString UBTTask_MinotaurShieldBlock::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s\nTarget: %s\nShield up %.1f-%.1f s, walk %.0f cm/s, stop at %.0f cm"),
		*Super::GetStaticDescription(),
		*TargetKey.SelectedKeyName.ToString(),
		MinDuration, MaxDuration, MoveSpeed, StopDistance);
}
