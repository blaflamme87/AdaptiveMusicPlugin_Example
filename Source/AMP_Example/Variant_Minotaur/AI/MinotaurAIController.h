// Cosmic Minotaur enemy AI controller.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameplayTagContainer.h"
#include "Perception/AIPerceptionTypes.h"
#include "MinotaurAIController.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UAISenseConfig_Hearing;
class UAISenseConfig_Damage;
class UBehaviorTree;
class UDamageType;
class APlayerState;

/** High-level behavior mode, mirrored into the blackboard as an enum key. */
UENUM(BlueprintType)
enum class EMinotaurAIState : uint8
{
	Patrol       UMETA(DisplayName = "Patrol"),
	Investigate  UMETA(DisplayName = "Investigate"),
	Attack       UMETA(DisplayName = "Attack")
};

/**
 *  AI controller for the Cosmic Minotaur.
 *  Perceives through sight, hearing and damage, runs a behavior tree, and drives the
 *  blackboard keys the tree branches on (AIState, TargetActor, InvestigateLocation, HomeLocation).
 *  Make a Blueprint child of this class to pick the behavior tree and tune the senses.
 */
UCLASS(Blueprintable)
class AMP_EXAMPLE_API AMinotaurAIController : public AAIController
{
	GENERATED_BODY()

public:

	AMinotaurAIController();

	/** Switches behavior mode: writes the blackboard key and sets the pawn's movement speed for that mode. */
	UFUNCTION(BlueprintCallable, Category = "Minotaur|AI")
	void SetAIState(EMinotaurAIState NewState);

	UFUNCTION(BlueprintPure, Category = "Minotaur|AI")
	EMinotaurAIState GetAIState() const { return CurrentState; }

	/** Movement speed for the current AI state (what SetAIState applies). Tasks that change speed restore this. */
	UFUNCTION(BlueprintPure, Category = "Minotaur|AI")
	float GetStateSpeed() const;

	/** Locks on to a target and switches to Attack. */
	UFUNCTION(BlueprintCallable, Category = "Minotaur|AI")
	void SetTarget(AActor* NewTarget);

	/** Drops the current target. Goes to Investigate (InvestigateLocation must be set) or back to Patrol. */
	UFUNCTION(BlueprintCallable, Category = "Minotaur|AI")
	void ClearTarget(bool bInvestigate);

	UFUNCTION(BlueprintPure, Category = "Minotaur|AI")
	AActor* GetTarget() const { return CurrentTarget.Get(); }

	/** Whether this actor is something the minotaur should attack. */
	UFUNCTION(BlueprintPure, Category = "Minotaur|AI")
	bool IsValidTarget(const AActor* Actor) const;

	/** Blackboard key names, shared with the behavior tree nodes. */
	const FName& GetTargetActorKey() const { return TargetActorKey; }
	const FName& GetInvestigateLocationKey() const { return InvestigateLocationKey; }

protected:

	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	/** Turns any damage the pawn takes into a damage-sense stimulus, so UGameplayStatics::ApplyDamage is "felt". */
	UFUNCTION()
	void HandlePawnTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);

	/** Behavior tree to run on possess. Its blackboard must have the keys named below. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI")
	TObjectPtr<UBehaviorTree> BehaviorTree;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Minotaur|AI")
	TObjectPtr<UAIPerceptionComponent> MinotaurPerception;

	UPROPERTY()
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	UPROPERTY()
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	UPROPERTY()
	TObjectPtr<UAISenseConfig_Damage> DamageConfig;

	/** Only attack pawns controlled by a player (otherwise any other pawn is a target). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI")
	bool bOnlyTargetPlayers = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI|Movement")
	float PatrolSpeed = 330.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI|Movement")
	float InvestigateSpeed = 510.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI|Movement")
	float AttackSpeed = 820.f;

	UPROPERTY(EditAnywhere, Category = "Minotaur|AI|Blackboard")
	FName AIStateKey = TEXT("AIState");

	UPROPERTY(EditAnywhere, Category = "Minotaur|AI|Blackboard")
	FName TargetActorKey = TEXT("TargetActor");

	UPROPERTY(EditAnywhere, Category = "Minotaur|AI|Blackboard")
	FName InvestigateLocationKey = TEXT("InvestigateLocation");

	UPROPERTY(EditAnywhere, Category = "Minotaur|AI|Blackboard")
	FName HomeLocationKey = TEXT("HomeLocation");

	// --- Adaptive music -------------------------------------------------------------------------------
	// The controller knows nothing about songs. While fighting a player it sets state tags on the pawn (below)
	// and makes that player the target of every Music component on the pawn, so the music plays for the
	// player it is after (each player in multiplayer hears only the enemies after them).

	/** Make the player being fought the target of the pawn's Music components. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI|Music")
	bool bTargetMusicAtPlayer = true;

	// --- State tags (GAS) ----------------------------------------------------------------------------
	// While fighting a player, the controller puts state tags on the pawn's ability system component (add one
	// in the Blueprint): HuntingTag while attacking, SearchingTag after losing them, EnragedTag at or below
	// EnragedHealthFraction. A Music component on the pawn (entries When = Owner Has Tags) turns them into music.

	/** Set the state tags on the pawn's ability system component. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI|State Tags")
	bool bSetStateTags = true;

	/** State tag while attacking a player. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI|State Tags")
	FGameplayTag HuntingTag;

	/** State tag while investigating after losing a player it was attacking. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI|State Tags")
	FGameplayTag SearchingTag;

	/** State tag while fighting at or below EnragedHealthFraction of its health (added on top of Hunting or Searching). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI|State Tags")
	FGameplayTag EnragedTag;

	/** Health fraction at or below which EnragedTag is set. 0 = never. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI|State Tags", meta = (ClampMin = "0", ClampMax = "1"))
	float EnragedHealthFraction = 0.5f;

	/** Writes the state tags from the fight state and health. */
	void UpdateStateTags();

	/** Removes every state tag. */
	void ClearStateTags();

	/** Updates the fight state and state tags for the current AI state. Called from SetAIState. */
	void UpdateFightState();

	/** Makes NewPlayer (or nobody) the target of the pawn's Music components. */
	void SetMusicTargetPlayer(APlayerState* NewPlayer);

private:

	EMinotaurAIState CurrentState = EMinotaurAIState::Patrol;

	TWeakObjectPtr<AActor> CurrentTarget;

	/** Player the pawn's Music components play for. Survives the player's respawn (PlayerState persists). */
	TWeakObjectPtr<APlayerState> MusicTargetPlayer;

	/** True from the moment it attacks a player until it gives up (drives the state tags). */
	bool bFightingPlayer = false;
};
