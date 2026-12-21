// Music demo: health pickup for both demo characters.

#include "MusicDemoHealthPickup.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "MusicDemoCharacter.h"
#include "MusicDemoCharacter_GAS.h"
#include "MusicDemoHealable.h"
#include "TimerManager.h"

AMusicDemoHealthPickup::AMusicDemoHealthPickup()
{
	PrimaryActorTick.bCanEverTick = false;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->SetSphereRadius(80.f);
	Collision->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Collision->SetGenerateOverlapEvents(true);
	RootComponent = Collision;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Collision);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
}

void AMusicDemoHealthPickup::BeginPlay()
{
	Super::BeginPlay();
	Collision->OnComponentBeginOverlap.AddDynamic(this, &AMusicDemoHealthPickup::OnOverlap);
}

void AMusicDemoHealthPickup::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RespawnTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void AMusicDemoHealthPickup::OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	TryHeal(OtherActor);
}

bool AMusicDemoHealthPickup::TryHeal(AActor* Actor)
{
	if (!HasAuthority() || !Collision->IsCollisionEnabled())
	{
		return false;
	}

	// Only players: the minotaur and spiders walk over pickups without using them.
	const APawn* Pawn = Cast<APawn>(Actor);
	if (!Pawn || !Pawn->IsPlayerControlled())
	{
		return false;
	}

	float Healed = 0.f;
	if (AMusicDemoCharacter* PushCharacter = Cast<AMusicDemoCharacter>(Actor))
	{
		Healed = PushCharacter->Heal(HealAmount);
	}
	else if (AMusicDemoCharacter_GAS* GASCharacter = Cast<AMusicDemoCharacter_GAS>(Actor))
	{
		Healed = GASCharacter->Heal(HealAmount);
	}
	else if (Actor->Implements<UMusicDemoHealable>())
	{
		// Blueprint-only characters (BP_MusicCharacter_BP) heal themselves through the interface.
		Healed = IMusicDemoHealable::Execute_ReceiveHeal(Actor, HealAmount);
	}

	if (Healed <= 0.f)
	{
		// Full health (or dead): leave the pickup for later.
		return false;
	}

	SetPickupActive(false);
	BP_OnPickedUp(Actor, Healed);
	GetWorld()->GetTimerManager().SetTimer(RespawnTimer, this, &AMusicDemoHealthPickup::Respawn, FMath::Max(RespawnTime, 0.01f), false);
	return true;
}

void AMusicDemoHealthPickup::SetPickupActive(bool bActive)
{
	SetActorHiddenInGame(!bActive);
	Collision->SetCollisionEnabled(bActive ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void AMusicDemoHealthPickup::Respawn()
{
	SetPickupActive(true);
	BP_OnRespawn();

	// Someone may already be standing on it: no new overlap event fires for them, so check now.
	TArray<AActor*> Overlapping;
	Collision->GetOverlappingActors(Overlapping, APawn::StaticClass());
	for (AActor* Actor : Overlapping)
	{
		if (TryHeal(Actor))
		{
			break;
		}
	}
}
