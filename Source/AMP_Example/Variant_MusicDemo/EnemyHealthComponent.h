// Simple enemy health: takes damage, plays an additive knock-back, dies (ragdoll or death animation, AI stopped).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EnemyHealthComponent.generated.h"

class UAnimSequenceBase;
class UDamageType;
class AController;
class ACharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FEnemyDamagedSignature, float, Health, float, MaxHealth);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FEnemyDiedSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FEnemyBlockedSignature, float, DamageTaken, FVector, HitFrom);

/**
 *  Add to an enemy Character. It listens to the owner's OnTakeAnyDamage (UGameplayStatics::ApplyDamage,
 *  projectiles, explosions), so the character class needs no code.
 *
 *  Hit react: GetHitReactRotation() returns a short world-space "knock back" rotation that leans the body away
 *  from the hit and springs back. Feed it to a Modify Bone node (Additive, World Space) in the Anim Blueprint,
 *  so it layers on top of whatever is playing (walk, attack montage) without interrupting it.
 *
 *  Death: stops movement and AI (the controller is unpossessed and destroyed, which also releases the
 *  minotaur's music focus) and turns off the capsule. Then the mesh goes ragdoll (if bRagdollOnDeath and it
 *  has a physics asset), keeping its velocity plus a shove away from the killing hit. Without a physics asset
 *  it plays DeathAnimation once instead. The body is removed after CorpseLifeSpan.
 *
 *  Respawn: if bRespawn, a fresh copy of the enemy (same class, class defaults) appears where this one started
 *  RespawnDelay seconds after it died, and gets a new AI controller.
 *
 *  Guard: while SetGuarding(true) is on (the minotaur's shield block and charge), hits whose source is inside the
 *  front cone (GuardHalfAngle) only deal GuardDamageMultiplier of their damage and get a smaller knock-back.
 *  Hits from the sides and back are not blocked.
 */
UCLASS(ClassGroup = (Enemy), meta = (BlueprintSpawnableComponent))
class AMP_EXAMPLE_API UEnemyHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEnemyHealthComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health", meta = (ClampMin = 1))
	float MaxHealth = 100.f;

	/** Seconds the body stays after death. 0 = forever. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Death", meta = (ClampMin = 0, Units = "s"))
	float CorpseLifeSpan = 8.f;

	/** Ragdoll on death. Needs a physics asset on the mesh; otherwise DeathAnimation plays. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Death")
	bool bRagdollOnDeath = true;

	/** Ragdoll: speed added away from the killing hit (horizontal). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Death", meta = (ClampMin = 0, Units = "cm/s", EditCondition = "bRagdollOnDeath"))
	float DeathShoveSpeed = 350.f;

	/** Ragdoll: upward speed added on death, so the body lifts a little as it falls. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Death", meta = (ClampMin = 0, Units = "cm/s", EditCondition = "bRagdollOnDeath"))
	float DeathLiftSpeed = 150.f;

	/**
	 *  Let the ragdoll's own bodies collide with each other. Off by default: on bulky meshes (the minotaur)
	 *  neighbouring capsules overlap, and colliding them makes the corpse squirm instead of settling.
	 *  Off also means corpses don't collide with other ragdolls.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Death", meta = (EditCondition = "bRagdollOnDeath"))
	bool bRagdollSelfCollision = false;

	/** Played once on death when not ragdolling (single-animation mode, holds the last frame). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Death")
	TObjectPtr<UAnimSequenceBase> DeathAnimation;

	/** Peak lean of the knock-back, in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Hit React", meta = (ClampMin = 0, ClampMax = 60, Units = "deg"))
	float HitReactAngle = 12.f;

	/** Time to reach the peak lean. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Hit React", meta = (ClampMin = 0.01, Units = "s"))
	float HitReactRiseTime = 0.05f;

	/** Time to spring back from the peak. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Hit React", meta = (ClampMin = 0.01, Units = "s"))
	float HitReactRecoverTime = 0.35f;

	/** While guarding, the fraction of damage that gets through from the front. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Guard", meta = (ClampMin = 0, ClampMax = 1))
	float GuardDamageMultiplier = 0.2f;

	/** While guarding, hits from within this angle of the facing direction are blocked. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Guard", meta = (ClampMin = 0, ClampMax = 180, Units = "deg"))
	float GuardHalfAngle = 65.f;

	/** Knock-back size on a blocked hit, as a fraction of HitReactAngle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Guard", meta = (ClampMin = 0, ClampMax = 1))
	float GuardHitReactScale = 0.3f;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FEnemyDamagedSignature OnDamaged;

	/** A hit was blocked by the guard. DamageTaken is what still got through. */
	UPROPERTY(BlueprintAssignable, Category = "Health|Guard")
	FEnemyBlockedSignature OnBlocked;

	/** Turns the frontal guard on or off (shield up / down). */
	UFUNCTION(BlueprintCallable, Category = "Health|Guard")
	void SetGuarding(bool bNewGuarding) { bGuarding = bNewGuarding; }

	UFUNCTION(BlueprintPure, Category = "Health|Guard")
	bool IsGuarding() const { return bGuarding; }

	/** Game time of the last hit taken (blocked or not), or a large negative number if never hit. */
	UFUNCTION(BlueprintPure, Category = "Health")
	float GetLastDamageTime() const { return LastDamageTime; }

	/** Spawn a fresh copy of this enemy where it started, RespawnDelay after it dies. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Respawn")
	bool bRespawn = true;

	/** Seconds from death to the respawn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Respawn", meta = (ClampMin = 0, Units = "s", EditCondition = "bRespawn"))
	float RespawnDelay = 30.f;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FEnemyDiedSignature OnDied;

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const { return bDead; }

	/** World-space additive rotation for the knock-back (zero when not reacting). */
	UFUNCTION(BlueprintPure, Category = "Health|Hit React")
	FRotator GetHitReactRotation() const { return HitReactRotation; }

	/** Starts a knock-back away from HitFrom (world location of the shot/explosion). */
	UFUNCTION(BlueprintCallable, Category = "Health|Hit React")
	void PlayHitReact(const FVector& HitFrom);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);

	void Die();

	/** Switches the mesh to physics. Returns false if it can't (no physics asset). */
	bool StartRagdoll(ACharacter* Character, const FVector& InheritedVelocity);

private:
	float Health = 0.f;
	bool bDead = false;

	/** Where the owner started (the respawn point). */
	FTransform SpawnTransform;

	/** Schedules the respawn on the world's timer manager (it outlives the corpse). */
	void ScheduleRespawn();
	bool bGuarding = false;
	float LastDamageTime = -1000.f;

	/** Scale of the knock-back being played (smaller for blocked hits). */
	float HitReactScale = 1.f;
	float CurrentHitReactAngle = 0.f;

	/** Where the last hit came from (world), for the death shove. */
	FVector LastHitFrom = FVector::ZeroVector;
	bool bHasLastHit = false;

	/** Knock-back state. */
	FVector HitReactAxis = FVector::ZeroVector;
	float HitReactTime = -1.f;
	FRotator HitReactRotation = FRotator::ZeroRotator;
};
