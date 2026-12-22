// Cosmic Minotaur enemy AI controller.

#include "MinotaurAIController.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AdaptiveMusicFocusComponent.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "MusicDemoTags.h"
#include "Variant_MusicDemo/EnemyHealthComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AIPerceptionSystem.h"
#include "Perception/AISense_Damage.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISenseConfig_Damage.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Sight.h"
#include "TimerManager.h"

AMinotaurAIController::AMinotaurAIController()
{
	MinotaurPerception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("MinotaurPerception"));

	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = 2000.f;
	SightConfig->LoseSightRadius = 2500.f;
	SightConfig->PeripheralVisionAngleDegrees = 70.f;
	SightConfig->SetMaxAge(5.f);
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;

	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	HearingConfig->HearingRange = 2500.f;
	HearingConfig->SetMaxAge(3.f);
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;

	DamageConfig = CreateDefaultSubobject<UAISenseConfig_Damage>(TEXT("DamageConfig"));
	DamageConfig->SetMaxAge(5.f);

	MinotaurPerception->ConfigureSense(*SightConfig);
	MinotaurPerception->ConfigureSense(*HearingConfig);
	MinotaurPerception->ConfigureSense(*DamageConfig);
	MinotaurPerception->SetDominantSense(UAISense_Sight::StaticClass());

	SetPerceptionComponent(*MinotaurPerception);

	HuntingFocusTag = MusicDemoTags::Enemy_Minotaur_Hunting;
	SearchingFocusTag = MusicDemoTags::Enemy_Minotaur_Searching;
	EnragedTag = MusicDemoTags::Enemy_Minotaur_Enraged;
	DistanceValueTag = MusicDemoTags::Music_Value_EnemyDistance;
}

void AMinotaurAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	MinotaurPerception->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &AMinotaurAIController::HandleTargetPerceptionUpdated);

	if (InPawn)
	{
		InPawn->OnTakeAnyDamage.AddUniqueDynamic(this, &AMinotaurAIController::HandlePawnTakeAnyDamage);
	}

	if (BehaviorTree)
	{
		RunBehaviorTree(BehaviorTree);
	}

	if (Blackboard && InPawn)
	{
		Blackboard->SetValueAsVector(HomeLocationKey, InPawn->GetActorLocation());
	}

	SetAIState(EMinotaurAIState::Patrol);
}

void AMinotaurAIController::OnUnPossess()
{
	if (APawn* TheOldPawn = GetPawn())
	{
		TheOldPawn->OnTakeAnyDamage.RemoveDynamic(this, &AMinotaurAIController::HandlePawnTakeAnyDamage);
	}
	MinotaurPerception->OnTargetPerceptionUpdated.RemoveDynamic(this, &AMinotaurAIController::HandleTargetPerceptionUpdated);

	// Clear the state tags before losing the pawn (its ability system and Music component live on it).
	ClearStateTags();
	SetMusicEngagedPlayer(nullptr);
	if (UAdaptiveMusicFocusComponent* Focus = GetMusicFocus())
	{
		Focus->RemoveFocusTag(HuntingFocusTag);
		Focus->RemoveFocusTag(SearchingFocusTag);
	}

	CurrentTarget.Reset();
	Super::OnUnPossess();
}

void AMinotaurAIController::SetAIState(EMinotaurAIState NewState)
{
	CurrentState = NewState;

	if (Blackboard)
	{
		Blackboard->SetValueAsEnum(AIStateKey, static_cast<uint8>(NewState));
	}

	if (ACharacter* Char = Cast<ACharacter>(GetPawn()))
	{
		if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			switch (NewState)
			{
			case EMinotaurAIState::Patrol:      Move->MaxWalkSpeed = PatrolSpeed; break;
			case EMinotaurAIState::Investigate: Move->MaxWalkSpeed = InvestigateSpeed; break;
			case EMinotaurAIState::Attack:      Move->MaxWalkSpeed = AttackSpeed; break;
			}
		}
	}

	UpdateMusicFocus();
}

float AMinotaurAIController::GetStateSpeed() const
{
	switch (CurrentState)
	{
	case EMinotaurAIState::Patrol:      return PatrolSpeed;
	case EMinotaurAIState::Investigate: return InvestigateSpeed;
	default:                            return AttackSpeed;
	}
}

void AMinotaurAIController::SetTarget(AActor* NewTarget)
{
	if (!IsValidTarget(NewTarget))
	{
		return;
	}

	CurrentTarget = NewTarget;
	if (Blackboard)
	{
		Blackboard->SetValueAsObject(TargetActorKey, NewTarget);
	}
	SetFocus(NewTarget);
	SetAIState(EMinotaurAIState::Attack);
}

void AMinotaurAIController::ClearTarget(bool bInvestigate)
{
	CurrentTarget.Reset();
	if (Blackboard)
	{
		Blackboard->ClearValue(TargetActorKey);
	}
	ClearFocus(EAIFocusPriority::Gameplay);
	SetAIState(bInvestigate ? EMinotaurAIState::Investigate : EMinotaurAIState::Patrol);
}

bool AMinotaurAIController::IsValidTarget(const AActor* Actor) const
{
	if (!IsValid(Actor) || Actor == GetPawn())
	{
		return false;
	}

	const APawn* TargetPawn = Cast<APawn>(Actor);
	if (!TargetPawn)
	{
		return false;
	}

	return !bOnlyTargetPlayers || TargetPawn->IsPlayerControlled();
}

void AMinotaurAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (!Actor || Actor == GetPawn())
	{
		return;
	}

	const TSubclassOf<UAISense> Sense = UAIPerceptionSystem::GetSenseClassForStimulus(this, Stimulus);

	if (Sense == UAISense_Sight::StaticClass())
	{
		if (!IsValidTarget(Actor))
		{
			return;
		}

		if (Stimulus.WasSuccessfullySensed())
		{
			SetTarget(Actor);
		}
		else if (Actor == CurrentTarget.Get())
		{
			// Lost sight of the target: go look where it was last seen.
			if (Blackboard)
			{
				Blackboard->SetValueAsVector(InvestigateLocationKey, Stimulus.StimulusLocation);
			}
			ClearTarget(true);
		}
	}
	else if (Sense == UAISense_Damage::StaticClass())
	{
		// Getting hit always turns the minotaur on its attacker.
		if (Stimulus.WasSuccessfullySensed())
		{
			if (IsValidTarget(Actor))
			{
				SetTarget(Actor);
			}
			else if (CurrentState != EMinotaurAIState::Attack && Blackboard)
			{
				Blackboard->SetValueAsVector(InvestigateLocationKey, Stimulus.StimulusLocation);
				SetAIState(EMinotaurAIState::Investigate);
			}
		}
	}
	else if (Sense == UAISense_Hearing::StaticClass())
	{
		// Noises pull it away from patrol, but never off a target it is fighting.
		if (Stimulus.WasSuccessfullySensed() && CurrentState != EMinotaurAIState::Attack && Blackboard)
		{
			Blackboard->SetValueAsVector(InvestigateLocationKey, Stimulus.StimulusLocation);
			SetAIState(EMinotaurAIState::Investigate);
		}
	}
}

void AMinotaurAIController::HandlePawnTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	if (!DamagedActor || Damage <= 0.f)
	{
		return;
	}

	AActor* InstigatorActor = (InstigatedBy && InstigatedBy->GetPawn()) ? InstigatedBy->GetPawn() : DamageCauser;
	const FVector EventLocation = InstigatorActor ? InstigatorActor->GetActorLocation() : DamagedActor->GetActorLocation();

	UAISense_Damage::ReportDamageEvent(this, DamagedActor, InstigatorActor, Damage, EventLocation, DamagedActor->GetActorLocation());

	// The health component may handle this damage after us: check the Enraged tag next tick.
	if (bSetStateTags)
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AMinotaurAIController::UpdateStateTags);
	}
}

UAdaptiveMusicFocusComponent* AMinotaurAIController::GetMusicFocus() const
{
	const APawn* MyPawn = GetPawn();
	return MyPawn ? MyPawn->FindComponentByClass<UAdaptiveMusicFocusComponent>() : nullptr;
}

void AMinotaurAIController::UpdateStateTags()
{
	APawn* ControlledPawn = GetPawn();
	if (!bSetStateTags || !ControlledPawn)
	{
		return;
	}
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(ControlledPawn);
	if (!ASC)
	{
		return;
	}

	bool bEnraged = false;
	if (bFightingPlayer && EnragedHealthFraction > 0.f)
	{
		const UEnemyHealthComponent* Health = ControlledPawn->FindComponentByClass<UEnemyHealthComponent>();
		bEnraged = Health && Health->GetMaxHealth() > 0.f && !Health->IsDead()
			&& Health->GetHealth() <= Health->GetMaxHealth() * EnragedHealthFraction;
	}
	const bool bHunting = bFightingPlayer && CurrentState == EMinotaurAIState::Attack;

	auto SetTag = [ASC](const FGameplayTag& Tag, bool bHas)
	{
		if (Tag.IsValid())
		{
			ASC->SetLooseGameplayTagCount(Tag, bHas ? 1 : 0);
		}
	};
	SetTag(HuntingFocusTag, bHunting);
	SetTag(SearchingFocusTag, bFightingPlayer && !bHunting);
	SetTag(EnragedTag, bEnraged);
}

void AMinotaurAIController::ClearStateTags()
{
	bFightingPlayer = false;
	UpdateStateTags();
}

void AMinotaurAIController::UpdateMusicFocus()
{
	{
		const APawn* TargetPawn = Cast<APawn>(CurrentTarget.Get());
		if (CurrentState == EMinotaurAIState::Attack)
		{
			bFightingPlayer = TargetPawn && TargetPawn->IsPlayerControlled();
		}
		else if (CurrentState == EMinotaurAIState::Patrol)
		{
			bFightingPlayer = false;
		}
		// Investigate keeps bFightingPlayer: searching for a player it was fighting still counts.
		UpdateStateTags();
	}

	UAdaptiveMusicFocusComponent* Focus = bDriveMusicFocus ? GetMusicFocus() : nullptr;
	if (!Focus)
	{
		return;
	}

	switch (CurrentState)
	{
	case EMinotaurAIState::Attack:
	{
		// SetAIState(Attack) is called after CurrentTarget is set, so this is the player we're fighting.
		const APawn* TargetPawn = Cast<APawn>(CurrentTarget.Get());
		SetMusicEngagedPlayer(TargetPawn ? TargetPawn->GetPlayerState() : nullptr);
		Focus->AddFocusTag(HuntingFocusTag);
		Focus->RemoveFocusTag(SearchingFocusTag);
		break;
	}

	case EMinotaurAIState::Investigate:
		// Still engaged only if we were fighting someone: "it lost you and it's looking for you".
		// A noise heard while patrolling investigates without touching the music.
		Focus->RemoveFocusTag(HuntingFocusTag);
		if (MusicEngagedPlayer.IsValid())
		{
			Focus->AddFocusTag(SearchingFocusTag);
		}
		break;

	case EMinotaurAIState::Patrol:
		SetMusicEngagedPlayer(nullptr);
		Focus->RemoveFocusTag(HuntingFocusTag);
		Focus->RemoveFocusTag(SearchingFocusTag);
		break;
	}
}

void AMinotaurAIController::SetMusicEngagedPlayer(APlayerState* NewPlayer)
{
	APlayerState* OldPlayer = MusicEngagedPlayer.Get();
	if (OldPlayer == NewPlayer)
	{
		return;
	}

	UAdaptiveMusicFocusComponent* Focus = GetMusicFocus();

	if (Focus && OldPlayer)
	{
		Focus->SetEngaged(OldPlayer, false);
	}

	MusicEngagedPlayer = NewPlayer;

	if (Focus && NewPlayer)
	{
		Focus->SetEngaged(NewPlayer, true);
	}

	FTimerManager& Timers = GetWorldTimerManager();
	if (NewPlayer && DistanceValueTag.IsValid())
	{
		UpdateMusicDistance();
		Timers.SetTimer(MusicDistanceTimer, this, &AMinotaurAIController::UpdateMusicDistance, DistanceUpdateInterval, true);
	}
	else
	{
		Timers.ClearTimer(MusicDistanceTimer);
	}
}

void AMinotaurAIController::UpdateMusicDistance()
{
	UAdaptiveMusicFocusComponent* Focus = GetMusicFocus();
	const APlayerState* Player = MusicEngagedPlayer.Get();
	const APawn* MyPawn = GetPawn();
	const APawn* PlayerPawn = Player ? Player->GetPawn() : nullptr;

	// Between the player's death and respawn there is no pawn; keep the last value.
	if (Focus && MyPawn && PlayerPawn)
	{
		Focus->SetValue(DistanceValueTag, FVector::Dist(MyPawn->GetActorLocation(), PlayerPawn->GetActorLocation()));
	}
}
