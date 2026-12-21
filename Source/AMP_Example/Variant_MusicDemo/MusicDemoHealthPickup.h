// Music demo: health pickup for the demo characters (C++ ones directly, Blueprint ones through IMusicDemoHealable).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MusicDemoHealthPickup.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;

/**
 *  Heals the player that walks into it, then hides and comes back after RespawnTime.
 *  A player at full health doesn't use it up. Set the look (mesh, material, rotation) in a Blueprint child.
 */
UCLASS(Blueprintable)
class AMP_EXAMPLE_API AMusicDemoHealthPickup : public AActor
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> Mesh;

public:
	AMusicDemoHealthPickup();

protected:
	/** HP restored (clamped to the character's max). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pickup", meta = (ClampMin = 0))
	float HealAmount = 150.f;

	/** Seconds until the pickup comes back after being used. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pickup", meta = (ClampMin = 0, Units = "s"))
	float RespawnTime = 20.f;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	/** Heals Actor if it is a demo character. Returns true if any HP was restored. */
	bool TryHeal(AActor* Actor);

	void SetPickupActive(bool bActive);
	void Respawn();

	/** Blueprint hook for effects and sounds when the pickup is used. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Pickup", meta = (DisplayName = "On Picked Up"))
	void BP_OnPickedUp(AActor* Healed, float AmountHealed);

	/** Blueprint hook for effects when the pickup comes back. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Pickup", meta = (DisplayName = "On Respawn"))
	void BP_OnRespawn();

private:
	FTimerHandle RespawnTimer;
};
