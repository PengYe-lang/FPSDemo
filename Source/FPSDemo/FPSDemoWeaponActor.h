#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPSDemoWeaponEnums.h"
#include "FPSDemoWeaponData.h"
#include "FPSDemoWeaponActor.generated.h"

class AFPSDemoCharacter;
class USkeletalMeshComponent;
class UAudioComponent;
class UInputMappingContext;
class UInputAction;
class USoundBase;
class UAnimMontage;
class UEnhancedInputComponent;
class UNiagaraSystem;
class UFPSDemoPickUpComponent;
struct FEnhancedInputActionEventBinding;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnWeaponReady);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAmmoChanged, int32, NewCurrentAmmo, int32, NewTotalAmmo);

UCLASS(MinimalAPI)
class AFPSDemoWeaponActor : public AActor
{
	GENERATED_BODY()

public:
	AFPSDemoWeaponActor();

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	bool Equip(AFPSDemoCharacter* TargetCharacter);

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void ActivateWeapon();

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void DeactivateWeapon();

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void DropWeapon();

	UFUNCTION(BlueprintPure, Category = "Weapon")
	bool IsActiveWeapon() const { return bIsActiveWeapon; }

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void Fire();

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void StopFire();

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void Reload();

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void StopView();
	UFUNCTION(BlueprintPure, Category = "Weapon|Ammo")
	int32 GetCurrentAmmo() const { return CurrentAmmo; }

	UFUNCTION(BlueprintPure, Category = "Weapon|Ammo")
	int32 GetTotalAmmo() const { return TotalAmmo; }

	UPROPERTY(BlueprintAssignable, Category = "Weapon|Ammo")
	FOnAmmoChanged OnAmmoChanged;

	void SetWeaponActionsLocked(bool bLocked);
	bool AreWeaponActionsLocked() const;
	bool IsAutoFireActive() const;
	EWeaponTargetSlot GetTargetSlot() const { return TargetSlot; }

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void TryBindInput();

	/** 应用武器的动画蓝图到持有角色的 FP/TP 网格。网络模式下作为安全网调用。 */
	void ApplyAnimBlueprints() const;

	UPROPERTY(BlueprintAssignable)
	FOnWeaponReady OnWeaponReady;

	bool HasAnyAmmo() const { return CurrentAmmo > 0 || TotalAmmo > 0; }
	void NotifyOwnerOutOfAmmo();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void HandlePickupComponentPostEquip();
	void EnablePickupComponent(bool bEnable);
	void ApplyDroppedPhysicsState();
	void DropWeaponPhysically(const FVector& ViewLoc, const FRotator& ViewRot);

	void AttachToOwningCharacterComponents();
	void DetachFromCharacterComponents(AFPSDemoCharacter* Character);
	void ShowWeaponMeshes(bool bShow);
	void HandleActivateWeaponVisuals(bool bFromReplication);
	void HandleDeactivateWeaponVisuals(bool bFromReplication);

	void Unholster();
	void BindInput();
	void UnbindInput();
	float PlayFPCharacterAndWeaponMontage(UAnimMontage* CharacterMontage, UAnimMontage* WeaponMontage);
	void PlayTPCharacterMontage(UAnimMontage* CharacterMontage);
	void PlaySound(USoundBase* SoundToPlay);

	void HandleFireFinished();
	void HandleReloadFinished();
	void RefillAmmo();
	void HandleViewFinished();

	void CacheMagazineReverseMesh();
	void CacheAimSocket();

	void SetStaticMeshComponentsOwnerVisibility();
	void SetStaticMeshComponentsVisibility(bool visible);

	void StopActiveSound();

	void HandleFireVFX(const FVector& HitPointLocal);

	// 输入事件
	void OnFirePressed();
	void OnFireReleased();

	void OnFireMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void OnReloadMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void OnViewMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	// RPC
	UFUNCTION(Server, Reliable)
	void ServerEquip(AFPSDemoCharacter* TargetCharacter);

	UFUNCTION(Server, Reliable)
	void ServerActivateWeapon();

	UFUNCTION(Server, Reliable)
	void ServerDeactivateWeapon();

	UFUNCTION(Server, Reliable)
	void ServerDropWeapon();

	UFUNCTION(Server, Reliable)
	void ServerStartFire();

	UFUNCTION(Server, Reliable)
	void ServerStopFire();

	UFUNCTION(Server, Reliable)
	void ServerReload();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayFireEffects(bool bWasAiming, FVector_NetQuantize ImpactPoint, bool bHadImpact);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastPlayReloadEffects();

	UFUNCTION(NetMulticast, Reliable)
	void MulticastFinishReloadEffects();

	// Replication callbacks
	UFUNCTION()
	void OnRep_OwningCharacter(AFPSDemoCharacter* PreviousOwner);

	UFUNCTION()
	void OnRep_IsEquipped();

	UFUNCTION()
	void OnRep_IsActiveWeapon();

private:
	// 客户端自动射击定时器
	FTimerHandle ClientAutoFireTimerHandle;

	// 客户端本地射击（预测）
	void ClientPlayFireEffects();

	bool CanEquip(AFPSDemoCharacter* TargetCharacter) const;

	bool CanLocalRequestFire() const;
	bool CanLocalRequestReload() const;

	bool CanServerFire() const;
	bool CanServerReload() const;

	bool HandleServerEquip(AFPSDemoCharacter* TargetCharacter);
	void HandleServerActivateWeapon();
	void HandleServerDeactivateWeapon();
	void HandleServerDropWeapon();

	void HandleServerStartFire();
	void HandleServerStopFire();
	void HandleServerAutoFire();

	void PerformServerFire();
	bool PerformServerLineTrace(FHitResult& OutHit, FVector& OutShotDirection) const;
	void ApplyServerDamage(const FHitResult& Hit, const FVector& ShotDirection);

	void HandleServerReloadRequest();
	void HandleServerReloadComplete();

	float GetReloadAnimationDuration() const;
	void NotifyWeaponReady();

	void ScheduleAutoDestroy();
	void CancelAutoDestroy();
	void HandleAutoDestroyTimerExpired();

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponData")
	UDataTable* WeaponDataTable = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponData")
	FName WeaponDataRowName = NAME_None;

	void ApplyWeaponData();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	USceneComponent* Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	USkeletalMeshComponent* WeaponMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	USkeletalMeshComponent* WeaponMeshStatic;

	UPROPERTY()
	EWeaponTargetSlot TargetSlot = EWeaponTargetSlot::Primary;

	UPROPERTY()
	UNiagaraSystem* FireVFX;

	UPROPERTY()
	TSubclassOf<UAnimInstance> FPCharacterAnimBlueprintClass;

	UPROPERTY()
	TSubclassOf<UAnimInstance> TPCharacterAnimBlueprintClass;

	UPROPERTY()
	UStaticMeshComponent* MagazineReverseMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon|Pickup")
	UFPSDemoPickUpComponent* PickupComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon|Aim", meta = (AllowPrivateAccess = "true"))
	USceneComponent* AimSocketComponent = nullptr;

	UPROPERTY()
	EWeaponFireMode FireMode = EWeaponFireMode::SemiAuto;

	UPROPERTY()
	float FireInterval = 0.17f;

	UPROPERTY()
	int MaxAmmo = 12;

	UPROPERTY()
	int DefaultMagazineNum = 2;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_AmmoChanged, Category = "Weapon|Ammo")
	int TotalAmmo = 0;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_AmmoChanged, Category = "Weapon|Ammo")
	int CurrentAmmo = 0;

	UFUNCTION()
	void OnRep_AmmoChanged();

	void BroadcastAmmoChanged();

	UPROPERTY()
	float BaseDamage = 20.f;

	UPROPERTY()
	float DamageVariance = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Input")
	UInputAction* FireAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Input")
	UInputAction* ReloadAction;

	UPROPERTY()
	USoundBase* UnholsterSound;

	UPROPERTY()
	USoundBase* FireSound;

	UPROPERTY()
	USoundBase* ReloadSound;
	UPROPERTY()
	USoundBase* ReloadEmptySound;

	UPROPERTY()
	USoundBase* ViewSound;

	UPROPERTY()
	UAnimMontage* C_UnholsterAnimation;

	UPROPERTY()
	UAnimMontage* C_FireAnimation;

	UPROPERTY()
	UAnimMontage* C_FireAimedAnimation;

	UPROPERTY()
	UAnimMontage* C_ReloadAnimation;

	UPROPERTY()
	UAnimMontage* C_ViewAnimation;

	UPROPERTY()
	UAnimMontage* W_UnholsterAnimation;

	UPROPERTY()
	UAnimMontage* W_FireAnimation;

	UPROPERTY()
	UAnimMontage* W_ReloadAnimation;

	UPROPERTY()
	UAnimMontage* TP_FireAnimation;

	UPROPERTY()
	UAnimMontage* TP_ReloadAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Attachment")
	FName AttachSocketName = TEXT("SOCKET_Weapon");

private:
	UPROPERTY(ReplicatedUsing = OnRep_IsEquipped)
	bool bIsEquipped = false;

	UPROPERTY(ReplicatedUsing = OnRep_IsActiveWeapon)
	bool bIsActiveWeapon = false;

	UPROPERTY(ReplicatedUsing = OnRep_OwningCharacter)
	AFPSDemoCharacter* OwningCharacter = nullptr;

	UPROPERTY()
	UEnhancedInputComponent* CachedInputComponent = nullptr;

	FEnhancedInputActionEventBinding* FirePressedBinding = nullptr;
	FEnhancedInputActionEventBinding* FireReleasedBinding = nullptr;
	FEnhancedInputActionEventBinding* ReloadBinding = nullptr;
	bool bIsPreviewInstance = false;
	TWeakObjectPtr<UAudioComponent> ActiveAudioComponent = nullptr;
	bool bSkipNextSound = false;

	bool bFireInputHeld = false;

	FTimerHandle ServerAutoFireTimerHandle;
	FTimerHandle ServerReloadTimerHandle;
	FTimerHandle PickupReactivateHandle;
	FTimerHandle WeaponReadyDelayTimerHandle;

	bool bPickupComponentDisabled = false;

	bool bWeaponActionsLocked = false;

	float LastServerFireTime = -100.f;

	FOnMontageEnded ReloadMontageEndedDelegate;
	FOnMontageEnded ViewMontageEndedDelegate;
	FOnMontageEnded FireMontageEndedDelegate;

	// --- Auto-destroy on ground ---
	UPROPERTY()
	float UnpickedLifeSpan = 5.f;

	FTimerHandle AutoDestroyTimerHandle;
};