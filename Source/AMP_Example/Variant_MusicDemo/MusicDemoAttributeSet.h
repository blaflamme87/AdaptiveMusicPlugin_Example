// Music demo: minimal GAS attribute set (Health / MaxHealth) for AMusicDemoCharacter_GAS.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "MusicDemoAttributeSet.generated.h"

/**
 *  Health and MaxHealth for the GAS music demo character.
 *  Music component entries can check these directly (Attribute Checks, e.g. Health < 0.3 of MaxHealth).
 */
UCLASS()
class AMP_EXAMPLE_API UMusicDemoAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UMusicDemoAttributeSet();

	/** Current health. Clamped to [0, MaxHealth]. */
	UPROPERTY(BlueprintReadOnly, Category = "Health", ReplicatedUsing = OnRep_Health)
	FGameplayAttributeData Health;
	ATTRIBUTE_ACCESSORS_BASIC(UMusicDemoAttributeSet, Health)

	/** Maximum health. */
	UPROPERTY(BlueprintReadOnly, Category = "Health", ReplicatedUsing = OnRep_MaxHealth)
	FGameplayAttributeData MaxHealth;
	ATTRIBUTE_ACCESSORS_BASIC(UMusicDemoAttributeSet, MaxHealth)

	//~Begin UAttributeSet interface
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const struct FGameplayEffectModCallbackData& Data) override;
	//~End UAttributeSet interface

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UFUNCTION()
	void OnRep_Health(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);
};
