// Enemy reactions: holds still during full-body montages and staggers (directional hit-react clip) on heavy damage.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EnemyReactionComponent.generated.h"

class ACharacter;
class UAnimInstance;
class UAnimMontage;
class UDamageType;
class AController;

/**
 *  Add next to UEnemyHealthComponent on an enemy Character.
 *
 *  Movement lock: while a montage with a track on one of FullBodySlots plays (a full-body attack, taunt, stagger
 *  or stun), the character's movement mode is set to None, so the AI can't slide it around. Walking comes back when
 *  the last such montage ends (not after death).
 *
 *  Stagger: damage adds up; once StaggerDamage has landed (within StaggerWindow of the previous hit) and
 *  StaggerCooldown has passed, it plays the front, back, left or right hit-react montage, picked from where the
 *  hit came from. Skipped while guarding (shield up) or dead. It interrupts whatever montage was playing, so a big
 *  hit cancels a swing. The procedural knock-back in UEnemyHealthComponent still plays on every hit.
 */
UCLASS(ClassGroup = (Enemy), meta = (BlueprintSpawnableComponent))
class AMP_EXAMPLE_API UEnemyReactionComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UEnemyReactionComponent();

	/** Hold still while a full-body montage plays. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reaction|Movement Lock")
	bool bLockMovementDuringFullBodyMontages = true;

	/** Montages with a track on any of these slots lock movement. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reaction|Movement Lock", meta = (EditCondition = "bLockMovementDuringFullBodyMontages"))
	TArray<FName> FullBodySlots;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reaction|Stagger")
	TObjectPtr<UAnimMontage> HitReactFront;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reaction|Stagger")
	TObjectPtr<UAnimMontage> HitReactBack;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reaction|Stagger")
	TObjectPtr<UAnimMontage> HitReactLeft;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reaction|Stagger")
	TObjectPtr<UAnimMontage> HitReactRight;

	/** Damage that has to add up before a stagger. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reaction|Stagger", meta = (ClampMin = "0"))
	float StaggerDamage = 60.f;

	/** The running total resets if no hit lands for this long. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reaction|Stagger", meta = (ClampMin = "0", Units = "s"))
	float StaggerWindow = 1.5f;

	/** Minimum time between staggers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reaction|Stagger", meta = (ClampMin = "0", Units = "s"))
	float StaggerCooldown = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reaction|Stagger", meta = (ClampMin = "0.1"))
	float StaggerPlayRate = 1.f;

	/** Plays the hit-react montage for a hit from HitFrom (world location). Returns false if none played. */
	UFUNCTION(BlueprintCallable, Category = "Reaction|Stagger")
	bool PlayStagger(const FVector& HitFrom);

protected:

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);

	UFUNCTION()
	void HandleMontageStarted(UAnimMontage* Montage);

	UFUNCTION()
	void HandleMontageEnded(UAnimMontage* Montage, bool bInterrupted);

private:

	bool IsFullBody(const UAnimMontage* Montage) const;
	bool IsDeadOrGuarding() const;
	void UpdateMovementLock();

	TWeakObjectPtr<ACharacter> OwnerCharacter;
	TWeakObjectPtr<UAnimInstance> BoundAnim;

	/** Full-body montages playing right now. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimMontage>> LockingMontages;

	bool bMovementLocked = false;
	float AccumulatedDamage = 0.f;
	float LastHitTime = -1000.f;
	float LastStaggerTime = -1000.f;
};
