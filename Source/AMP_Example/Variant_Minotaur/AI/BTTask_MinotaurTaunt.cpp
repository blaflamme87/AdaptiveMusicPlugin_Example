// Behavior tree task + decorator: the Cosmic Minotaur's "spotted you" taunt.

#include "BTTask_MinotaurTaunt.h"

#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

// --- Task -------------------------------------------------------------------------------------------------

UBTTask_MinotaurTaunt::UBTTask_MinotaurTaunt()
{
	NodeName = TEXT("Minotaur Taunt");
	bCreateNodeInstance = true;
	bNotifyTick = true;

	TargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTTask_MinotaurTaunt, TargetKey), AActor::StaticClass());
	TargetKey.SelectedKeyName = TEXT("TargetActor");
	TauntedTargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTTask_MinotaurTaunt, TauntedTargetKey), AActor::StaticClass());
	TauntedTargetKey.SelectedKeyName = TEXT("TauntedTarget");
	TauntTimeKey.AddFloatFilter(this, GET_MEMBER_NAME_CHECKED(UBTTask_MinotaurTaunt, TauntTimeKey));
	TauntTimeKey.SelectedKeyName = TEXT("TauntTime");
}

void UBTTask_MinotaurTaunt::InitializeFromAsset(UBehaviorTree& Asset)
{
	Super::InitializeFromAsset(Asset);

	if (const UBlackboardData* BBAsset = GetBlackboardAsset())
	{
		TargetKey.ResolveSelectedKey(*BBAsset);
		TauntedTargetKey.ResolveSelectedKey(*BBAsset);
		TauntTimeKey.ResolveSelectedKey(*BBAsset);
	}
}

EBTNodeResult::Type UBTTask_MinotaurTaunt::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIC = OwnerComp.GetAIOwner();
	ACharacter* Char = AIC ? Cast<ACharacter>(AIC->GetPawn()) : nullptr;
	UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
	AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TargetKey.SelectedKeyName)) : nullptr;
	UAnimInstance* Anim = (Char && Char->GetMesh()) ? Char->GetMesh()->GetAnimInstance() : nullptr;
	if (!Char || !Anim || !TauntMontage || !IsValid(Target))
	{
		return EBTNodeResult::Failed;
	}

	// Mark the taunt as used right away, so an abort doesn't make him start over.
	BB->SetValueAsObject(TauntedTargetKey.SelectedKeyName, Target);
	BB->SetValueAsFloat(TauntTimeKey.SelectedKeyName, Char->GetWorld()->GetTimeSeconds());

	AIC->StopMovement();
	if (Char->PlayAnimMontage(TauntMontage, PlayRate) <= 0.f)
	{
		return EBTNodeResult::Failed;
	}
	if (StartTime > 0.f)
	{
		Anim->Montage_SetPosition(TauntMontage, StartTime);
	}

	CachedCharacter = Char;
	CachedTarget = Target;
	ActiveMontage = TauntMontage;
	Elapsed = 0.f;
	return EBTNodeResult::InProgress;
}

void UBTTask_MinotaurTaunt::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	ACharacter* Char = CachedCharacter.Get();
	if (!Char)
	{
		Cleanup();
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	if (const AActor* Target = CachedTarget.Get())
	{
		FVector To = Target->GetActorLocation() - Char->GetActorLocation();
		To.Z = 0.f;
		if (!To.IsNearlyZero())
		{
			const float Yaw = Char->GetActorRotation().Yaw;
			const float Delta = FMath::FindDeltaAngleDegrees(Yaw, To.Rotation().Yaw);
			const float Step = TurnRate * DeltaSeconds;
			Char->SetActorRotation(FRotator(0.f, Yaw + FMath::Clamp(Delta, -Step, Step), 0.f));
		}
	}

	Elapsed += DeltaSeconds;
	const UAnimInstance* Anim = Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr;
	if (Elapsed >= Duration || !Anim || !Anim->Montage_IsPlaying(ActiveMontage))
	{
		Cleanup();
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}

EBTNodeResult::Type UBTTask_MinotaurTaunt::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	Cleanup();
	return EBTNodeResult::Aborted;
}

void UBTTask_MinotaurTaunt::Cleanup()
{
	ACharacter* Char = CachedCharacter.Get();
	if (Char && ActiveMontage)
	{
		if (UAnimInstance* Anim = Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr)
		{
			Anim->Montage_Stop(BlendOutTime, ActiveMontage);
		}
	}
	ActiveMontage = nullptr;
	CachedCharacter.Reset();
	CachedTarget.Reset();
}

FString UBTTask_MinotaurTaunt::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s\n%s from %.2f s for %.1f s (x%.2f)"),
		*Super::GetStaticDescription(),
		TauntMontage ? *TauntMontage->GetName() : TEXT("(no montage)"),
		StartTime, Duration, PlayRate);
}

// --- Decorator --------------------------------------------------------------------------------------------

UBTDecorator_MinotaurTauntReady::UBTDecorator_MinotaurTauntReady()
{
	NodeName = TEXT("Minotaur Taunt Ready");
	bAllowAbortNone = true;
	bAllowAbortLowerPri = false;
	bAllowAbortChildNodes = false;
	FlowAbortMode = EBTFlowAbortMode::None;

	TargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTDecorator_MinotaurTauntReady, TargetKey), AActor::StaticClass());
	TargetKey.SelectedKeyName = TEXT("TargetActor");
	TauntedTargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTDecorator_MinotaurTauntReady, TauntedTargetKey), AActor::StaticClass());
	TauntedTargetKey.SelectedKeyName = TEXT("TauntedTarget");
	TauntTimeKey.AddFloatFilter(this, GET_MEMBER_NAME_CHECKED(UBTDecorator_MinotaurTauntReady, TauntTimeKey));
	TauntTimeKey.SelectedKeyName = TEXT("TauntTime");
}

void UBTDecorator_MinotaurTauntReady::InitializeFromAsset(UBehaviorTree& Asset)
{
	Super::InitializeFromAsset(Asset);

	if (const UBlackboardData* BBAsset = GetBlackboardAsset())
	{
		TargetKey.ResolveSelectedKey(*BBAsset);
		TauntedTargetKey.ResolveSelectedKey(*BBAsset);
		TauntTimeKey.ResolveSelectedKey(*BBAsset);
	}
}

bool UBTDecorator_MinotaurTauntReady::CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const
{
	const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
	const AAIController* AIC = OwnerComp.GetAIOwner();
	const APawn* Pawn = AIC ? AIC->GetPawn() : nullptr;
	const AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TargetKey.SelectedKeyName)) : nullptr;
	if (!Pawn || !IsValid(Target))
	{
		return false;
	}

	const float Distance = FVector::Dist2D(Pawn->GetActorLocation(), Target->GetActorLocation());
	if (Distance < MinDistance || Distance > MaxDistance)
	{
		return false;
	}

	const AActor* Taunted = Cast<AActor>(BB->GetValueAsObject(TauntedTargetKey.SelectedKeyName));
	if (Taunted != Target)
	{
		return true;
	}
	const float Since = Pawn->GetWorld()->GetTimeSeconds() - BB->GetValueAsFloat(TauntTimeKey.SelectedKeyName);
	return Since >= RetauntDelay;
}

FString UBTDecorator_MinotaurTauntReady::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s: new target, or %.0f s since the last taunt\n%.0f-%.0f cm away"),
		*Super::GetStaticDescription(), RetauntDelay, MinDistance, MaxDistance);
}
