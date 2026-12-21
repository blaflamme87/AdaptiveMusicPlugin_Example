// Behavior tree task: the Cosmic Minotaur swings at its target.

#include "BTTask_MinotaurMeleeAttack.h"

#include "AIController.h"
#include "AnimNotify_MinotaurMeleeHit.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

UBTTask_MinotaurMeleeAttack::UBTTask_MinotaurMeleeAttack()
{
	NodeName = TEXT("Minotaur Melee Attack");
	bCreateNodeInstance = true; // keeps per-AI state (combo index, bound delegates)
	bNotifyTick = false;

	TargetKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTTask_MinotaurMeleeAttack, TargetKey), AActor::StaticClass());
	TargetKey.SelectedKeyName = TEXT("TargetActor");
}

void UBTTask_MinotaurMeleeAttack::InitializeFromAsset(UBehaviorTree& Asset)
{
	Super::InitializeFromAsset(Asset);

	if (const UBlackboardData* BBAsset = GetBlackboardAsset())
	{
		TargetKey.ResolveSelectedKey(*BBAsset);
	}
}

EBTNodeResult::Type UBTTask_MinotaurMeleeAttack::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIC = OwnerComp.GetAIOwner();
	ACharacter* Char = AIC ? Cast<ACharacter>(AIC->GetPawn()) : nullptr;
	UAnimInstance* Anim = (Char && Char->GetMesh()) ? Char->GetMesh()->GetAnimInstance() : nullptr;
	if (!Char || !Anim || AttackMontages.IsEmpty())
	{
		return EBTNodeResult::Failed;
	}

	const UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
	AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TargetKey.SelectedKeyName)) : nullptr;

	// Square up to the target before swinging.
	if (Target)
	{
		FVector ToTarget = Target->GetActorLocation() - Char->GetActorLocation();
		ToTarget.Z = 0.f;
		if (!ToTarget.IsNearlyZero())
		{
			Char->SetActorRotation(ToTarget.Rotation());
		}
	}

	const int32 Index = bPlayInOrder ? (NextMontageIndex % AttackMontages.Num()) : FMath::RandRange(0, AttackMontages.Num() - 1);
	NextMontageIndex = Index + 1;

	UAnimMontage* Montage = AttackMontages[Index];
	if (!Montage)
	{
		return EBTNodeResult::Failed;
	}

	const float Duration = Char->PlayAnimMontage(Montage, PlayRate);
	if (Duration <= 0.f)
	{
		return EBTNodeResult::Failed;
	}

	CachedOwnerComp = &OwnerComp;
	CachedCharacter = Char;
	CachedTarget = Target;
	ActiveMontage = Montage;

	Anim->OnMontageEnded.AddUniqueDynamic(this, &UBTTask_MinotaurMeleeAttack::HandleMontageEnded);

	// Hit time: the montage's Minotaur Melee Hit notify if it has one, else HitTimeFraction of its length.
	float NotifyTime = -1.f;
	float HitDelay = Duration * HitTimeFraction;
	if (UAnimNotify_MinotaurMeleeHit::FindInMontage(Montage, NotifyTime) && NotifyTime >= 0.f)
	{
		HitDelay = NotifyTime / FMath::Max(0.01f, PlayRate * Montage->RateScale);
	}

	if (UWorld* World = Char->GetWorld())
	{
		World->GetTimerManager().SetTimer(HitTimer, FTimerDelegate::CreateUObject(this, &UBTTask_MinotaurMeleeAttack::ApplyHit),
			FMath::Max(0.01f, HitDelay), false);
	}

	return EBTNodeResult::InProgress;
}

EBTNodeResult::Type UBTTask_MinotaurMeleeAttack::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	ACharacter* Char = CachedCharacter.Get();
	UAnimMontage* Montage = ActiveMontage;

	// Unbind first so stopping the montage does not finish the task a second time.
	Cleanup();

	if (Char && Montage)
	{
		Char->StopAnimMontage(Montage);
	}

	return EBTNodeResult::Aborted;
}

void UBTTask_MinotaurMeleeAttack::HandleMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != ActiveMontage)
	{
		return;
	}

	UBehaviorTreeComponent* OwnerComp = CachedOwnerComp.Get();
	Cleanup();

	if (OwnerComp)
	{
		FinishLatentTask(*OwnerComp, bInterrupted ? EBTNodeResult::Failed : EBTNodeResult::Succeeded);
	}
}

void UBTTask_MinotaurMeleeAttack::ApplyHit()
{
	ACharacter* Char = CachedCharacter.Get();
	AActor* Target = CachedTarget.Get();
	if (!Char || !IsValid(Target))
	{
		return;
	}

	FVector ToTarget = Target->GetActorLocation() - Char->GetActorLocation();
	ToTarget.Z = 0.f;

	const bool bInReach = ToTarget.Size() <= HitRange;
	const bool bInFront = FVector::DotProduct(ToTarget.GetSafeNormal(), Char->GetActorForwardVector()) > 0.25f;

	if (bInReach && bInFront)
	{
		UGameplayStatics::ApplyDamage(Target, Damage, Char->GetController(), Char, UDamageType::StaticClass());

		float NotifyTime = 0.f;
		const UAnimNotify_MinotaurMeleeHit* Hit = UAnimNotify_MinotaurMeleeHit::FindInMontage(ActiveMontage, NotifyTime);
		ACharacter* TargetChar = Cast<ACharacter>(Target);
		if (Hit && TargetChar && (Hit->KnockbackSpeed > 0.f || Hit->KnockbackLift > 0.f))
		{
			TargetChar->LaunchCharacter(ToTarget.GetSafeNormal() * Hit->KnockbackSpeed + FVector::UpVector * Hit->KnockbackLift, true, true);
		}
	}
}

void UBTTask_MinotaurMeleeAttack::Cleanup()
{
	if (ACharacter* Char = CachedCharacter.Get())
	{
		if (UWorld* World = Char->GetWorld())
		{
			World->GetTimerManager().ClearTimer(HitTimer);
		}
		if (UAnimInstance* Anim = Char->GetMesh() ? Char->GetMesh()->GetAnimInstance() : nullptr)
		{
			Anim->OnMontageEnded.RemoveDynamic(this, &UBTTask_MinotaurMeleeAttack::HandleMontageEnded);
		}
	}

	ActiveMontage = nullptr;
	CachedTarget.Reset();
	CachedCharacter.Reset();
	CachedOwnerComp.Reset();
}

FString UBTTask_MinotaurMeleeAttack::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s\nTarget: %s\n%d montage(s), %s\nDamage %.0f within %.0f cm"),
		*Super::GetStaticDescription(),
		*TargetKey.SelectedKeyName.ToString(),
		AttackMontages.Num(),
		bPlayInOrder ? TEXT("in order") : TEXT("random"),
		Damage, HitRange);
}
