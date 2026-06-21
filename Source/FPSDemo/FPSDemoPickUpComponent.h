#pragma once

#include "CoreMinimal.h"
#include "Components/SphereComponent.h"
#include "FPSDemoPickUpComponent.generated.h"

class AFPSDemoCharacter;
class AFPSDemoWeaponActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPickUp, AFPSDemoCharacter*, PickUpCharacter);

UCLASS(MinimalAPI, Blueprintable, BlueprintType)
class UFPSDemoPickUpComponent : public USphereComponent
{
	GENERATED_BODY()

public:
	UFPSDemoPickUpComponent();

	/** 玩家成功拾取武器时回调 */
	UPROPERTY(BlueprintAssignable, Category = "Interaction")
	FOnPickUp OnPickUp;

	void TryPickup(AFPSDemoCharacter* Character);

	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void OnRegister() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(struct FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	UFUNCTION()
	void OnSphereBeginOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void OnSphereEndOverlap(UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

private:
	/** 缓存父级武器，避免每次 Cast */
	UPROPERTY(Transient)
	AFPSDemoWeaponActor* CachedWeapon = nullptr;

	void CacheWeaponFromOwner();

	void ProcessCurrentOverlaps();   // ★ 新增，供 Tick 调用
};