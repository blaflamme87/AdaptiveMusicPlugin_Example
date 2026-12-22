// Simple enemy health: takes damage, plays an additive knock-back, dies (ragdoll or death animation, AI stopped).

#include "EnemyHealthComponent.h"

#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "BrainComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "TimerManager.h"

UEnemyHealthComponent::UEnemyHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // only ticks while a knock-back plays
}

void UEnemyHealthComponent::BeginPlay()
{
	Super::BeginPlay();

	Health = MaxHealth;
	if (AActor* Owner = GetOwner())
	{
		SpawnTransform = Owner->GetActorTransform();
		Owner->OnTakeAnyDamage.AddDynamic(this, &UEnemyHealthComponent::HandleTakeAnyDamage);
	}
}

void UEnemyHealthComponent::HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	if (bDead || Damage <= 0.f)
	{
		return;
	}

	if (const UWorld* World = GetWorld())
	{
		LastDamageTime = World->GetTimeSeconds();
	}

	// Where the hit came from: the projectile/explosion, else the instigator's pawn.
	const AActor* Source = DamageCauser ? DamageCauser : (InstigatedBy ? InstigatedBy->GetPawn() : nullptr);

	// Guard: hits from the front cone are mostly blocked.
	bool bBlocked = false;
	if (bGuarding && Source && GetOwner())
	{
		FVector ToSource = Source->GetActorLocation() - GetOwner()->GetActorLocation();
		ToSource.Z = 0.f;
		const float MinDot = FMath::Cos(FMath::DegreesToRadians(GuardHalfAngle));
		if (ToSource.Normalize() && FVector::DotProduct(ToSource, GetOwner()->GetActorForwardVector()) >= MinDot)
		{
			bBlocked = true;
			Damage *= GuardDamageMultiplier;
		}
	}

	Health = FMath::Max(0.f, Health - Damage);
	OnDamaged.Broadcast(Health, MaxHealth);

	if (Source)
	{
		LastHitFrom = Source->GetActorLocation();
		bHasLastHit = true;
		HitReactScale = bBlocked ? GuardHitReactScale : 1.f;
		PlayHitReact(LastHitFrom);
		HitReactScale = 1.f;
		if (bBlocked)
		{
			OnBlocked.Broadcast(Damage, LastHitFrom);
		}
	}

	if (Health <= 0.f)
	{
		Die();
	}
}

void UEnemyHealthComponent::PlayHitReact(const FVector& HitFrom)
{
	const AActor* Owner = GetOwner();
	if (!Owner || bDead)
	{
		return;
	}

	FVector Away = Owner->GetActorLocation() - HitFrom;
	Away.Z = 0.f;
	if (!Away.Normalize())
	{
		Away = -Owner->GetActorForwardVector();
	}

	// Rotating "up" toward Away: axis = Up x Away (right-hand rule).
	HitReactAxis = FVector::CrossProduct(FVector::UpVector, Away).GetSafeNormal();
	HitReactTime = 0.f;
	CurrentHitReactAngle = HitReactAngle * HitReactScale;
	SetComponentTickEnabled(true);
}

void UEnemyHealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (HitReactTime < 0.f)
	{
		SetComponentTickEnabled(false);
		return;
	}

	HitReactTime += DeltaTime;

	// Fast ease-out rise, then a smooth spring back.
	float Alpha;
	if (HitReactTime < HitReactRiseTime)
	{
		Alpha = FMath::InterpEaseOut(0.f, 1.f, HitReactTime / HitReactRiseTime, 2.f);
	}
	else
	{
		const float T = (HitReactTime - HitReactRiseTime) / HitReactRecoverTime;
		Alpha = T >= 1.f ? 0.f : FMath::InterpEaseInOut(1.f, 0.f, T, 2.f);
	}

	if (Alpha <= 0.f && HitReactTime >= HitReactRiseTime)
	{
		HitReactTime = -1.f;
		HitReactRotation = FRotator::ZeroRotator;
		SetComponentTickEnabled(false);
		return;
	}

	HitReactRotation = FQuat(HitReactAxis, FMath::DegreesToRadians(CurrentHitReactAngle * Alpha)).Rotator();
}

void UEnemyHealthComponent::Die()
{
	if (bDead)
	{
		return;
	}
	bDead = true;

	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (Character)
	{
		// Read before movement is stopped: the ragdoll carries on with it (a lunging spider keeps flying).
		const FVector InheritedVelocity = Character->GetVelocity();

		// Stop thinking and moving. Unpossessing also lets the minotaur controller release the music focus.
		if (AAIController* AIC = Cast<AAIController>(Character->GetController()))
		{
			if (UBrainComponent* Brain = AIC->GetBrainComponent())
			{
				Brain->StopLogic(TEXT("Dead"));
			}
			AIC->StopMovement();
			AIC->UnPossess();
			AIC->Destroy();
		}

		if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
			Move->DisableMovement();
		}

		// Bullets and the player pass through the body from now on.
		if (UCapsuleComponent* Capsule = Character->GetCapsuleComponent())
		{
			Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}

		if (USkeletalMeshComponent* Mesh = Character->GetMesh())
		{
			if (UAnimInstance* Anim = Mesh->GetAnimInstance())
			{
				Anim->Montage_Stop(0.1f);
			}
			const bool bRagdolled = bRagdollOnDeath && StartRagdoll(Character, InheritedVelocity);
			if (!bRagdolled && DeathAnimation)
			{
				Mesh->PlayAnimation(DeathAnimation, false);
			}
		}
	}

	HitReactTime = -1.f;
	HitReactRotation = FRotator::ZeroRotator;
	SetComponentTickEnabled(false);

	OnDied.Broadcast();

	if (bRespawn)
	{
		ScheduleRespawn();
	}

	if (CorpseLifeSpan > 0.f && GetOwner())
	{
		GetOwner()->SetLifeSpan(CorpseLifeSpan);
	}
}

void UEnemyHealthComponent::ScheduleRespawn()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || !World->IsGameWorld())
	{
		return;
	}

	// Everything the timer needs is copied: the owner is destroyed (CorpseLifeSpan) before it fires.
	TWeakObjectPtr<UWorld> WeakWorld = World;
	TWeakObjectPtr<ULevel> WeakLevel = Owner->GetLevel();
	const TSubclassOf<AActor> EnemyClass = Owner->GetClass();
	const FTransform Where = SpawnTransform;

	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakWorld, WeakLevel, EnemyClass, Where]()
	{
		UWorld* TheWorld = WeakWorld.Get();
		if (!TheWorld || TheWorld->bIsTearingDown || !EnemyClass)
		{
			return;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		Params.OverrideLevel = WeakLevel.Get(); // same level as the original (e.g. inside a Level Instance)
		AActor* NewEnemy = TheWorld->SpawnActor<AActor>(EnemyClass, Where, Params);
		if (APawn* NewPawn = Cast<APawn>(NewEnemy))
		{
			if (!NewPawn->GetController())
			{
				NewPawn->SpawnDefaultController();
			}
		}
	}), FMath::Max(0.01f, RespawnDelay), false);
}

bool UEnemyHealthComponent::StartRagdoll(ACharacter* Character, const FVector& InheritedVelocity)
{
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh || !Mesh->GetPhysicsAsset())
	{
		return false;
	}

	// Attached props (the minotaur's shield) must not collide with the body they're attached to.
	TArray<USceneComponent*> Attached;
	Mesh->GetChildrenComponents(true, Attached);
	for (USceneComponent* Child : Attached)
	{
		if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Child))
		{
			Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	Mesh->SetCollisionProfileName(TEXT("Ragdoll"));
	if (!bRagdollSelfCollision)
	{
		// Bodies of one mesh collide through its own object type (PhysicsBody for the Ragdoll profile).
		Mesh->SetCollisionResponseToChannel(Mesh->GetCollisionObjectType(), ECR_Ignore);
	}
	Mesh->SetAllBodiesSimulatePhysics(true);
	Mesh->SetSimulatePhysics(true);
	Mesh->WakeAllRigidBodies();
	Mesh->bBlendPhysics = true;

	// Keep the momentum it had, plus a shove away from the killing hit.
	FVector Away = FVector::ZeroVector;
	if (bHasLastHit)
	{
		Away = Character->GetActorLocation() - LastHitFrom;
		Away.Z = 0.f;
		Away = Away.GetSafeNormal();
	}
	const FVector Launch = InheritedVelocity + Away * DeathShoveSpeed + FVector::UpVector * DeathLiftSpeed;
	Mesh->SetAllPhysicsLinearVelocity(Launch);

	return true;
}
