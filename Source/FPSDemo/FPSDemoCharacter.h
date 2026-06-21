#pragma once

#include "CoreMinimal.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "TimerManager.h"
#include "GameFramework/GameModeBase.h"
#include "FPSDemoCharacter.generated.h"

class UInputComponent;
class USkeletalMeshComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class AFPSDemoWeaponActor;
enum class EWeaponTargetSlot : uint8;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

UENUM(BlueprintType)
enum class EWeaponSlot : uint8
{
	Primary UMETA(DisplayName = "Primary"),
	Secondary UMETA(DisplayName = "Secondary")
};

UCLASS(MinimalAPI, config = Game)
class AFPSDemoCharacter : public ACharacter
{
	GENERATED_BODY()

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Mesh, meta = (AllowPrivateAccess = "true"))
	USkeletalMeshComponent* Mesh1P;

private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera, meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FirstPersonCameraComponent;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputMappingContext* DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	UInputMappingContext* WeaponMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* JumpAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* MoveAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* SprintAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* LookAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* SwitchWeaponAction;

	/** 死亡后多少秒重生 */
	UPROPERTY(EditDefaultsOnly, Category = "Respawn", meta = (AllowPrivateAccess = "true"))
	float RespawnDelay = 5.f;

	/** 记录死亡前控制该角色的 Controller，用于重生时复用 */
	UPROPERTY()
	TWeakObjectPtr<AController> CachedController;

	/** 服务器端用于延迟重生的计时器 */
	FTimerHandle RespawnTimerHandle;

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态")
	float WalkSpeed = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态")
	float SprintSpeed = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态")
	float AimSpeed = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态", ReplicatedUsing = OnRep_Aiming)
	bool Aiming = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态")
	bool CanAim = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态", ReplicatedUsing = OnRep_Sprinting)
	bool Sprinting = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态")
	bool CanSprint = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态")
	bool Reloading = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态")
	bool Viewing = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态")
	float MaxHP = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "角色|状态", Replicated)
	float CurrentHP;

	UPROPERTY(BlueprintReadOnly, Category = "角色|状态", ReplicatedUsing = OnRep_IsDead)
	bool bIsDead = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "角色|武器")
	AFPSDemoWeaponActor* CurrentWeaponActor = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "角色|武器", ReplicatedUsing = OnRep_PrimaryWeaponActor)
	AFPSDemoWeaponActor* PrimaryWeaponActor = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "角色|武器", ReplicatedUsing = OnRep_SecondaryWeaponActor)
	AFPSDemoWeaponActor* SecondaryWeaponActor = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "角色|武器", ReplicatedUsing = OnRep_CurrentWeaponSlot)
	EWeaponSlot CurrentWeaponSlot = EWeaponSlot::Primary;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "角色|武器")
	TSubclassOf<AFPSDemoWeaponActor> DefaultPrimaryWeaponClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "角色|武器")
	TSubclassOf<AFPSDemoWeaponActor> DefaultWeaponClass;

	UFUNCTION(BlueprintCallable, Category = "角色|武器")
	bool EquipWeaponActor(AFPSDemoWeaponActor* NewWeapon);

	UFUNCTION(BlueprintCallable, Category = "角色|武器")
	bool EquipWeaponActorInSlot(AFPSDemoWeaponActor* NewWeapon, EWeaponSlot Slot);

	UFUNCTION(BlueprintCallable, Category = "角色|武器")
	void SwitchWeapon();

	AFPSDemoCharacter();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void NotifyControllerChanged() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void HandleActiveWeaponOutOfAmmo(AFPSDemoWeaponActor* DepletedWeapon);

	virtual float TakeDamage(
		float DamageAmount,
		const FDamageEvent& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser
	) override;

	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);

	UFUNCTION(BlueprintCallable, Category = "角色|运动")
	void Aim();

	UFUNCTION(BlueprintCallable, Category = "角色|运动")
	void StopAim();

	UFUNCTION(BlueprintCallable, Category = "角色|运动")
	void Sprint();

	UFUNCTION(BlueprintCallable, Category = "角色|运动")
	void StopSprint();

	/** 如果玩家仍在按住 Shift 键，自动恢复冲刺（供武器系统在开火/换弹结束后调用） */
	void TryResumeSprint();

	/** 重置第一人称动画蓝图到角色默认值（死亡/重生时调用） */
	void ResetFirstPersonAnimBP();

	USkeletalMeshComponent* GetMesh1P() const { return Mesh1P; }
	UCameraComponent* GetFirstPersonCameraComponent() const { return FirstPersonCameraComponent; }
	bool CanEquipWeaponInSlot(EWeaponTargetSlot SlotType, const AFPSDemoWeaponActor* Weapon = nullptr) const;

	UFUNCTION(Client, Reliable)
	void ClientOnHitEvent();

	UFUNCTION(Client, Reliable)
	void ClientOnHittedEvent();

	UFUNCTION(Client, Reliable)
	void ClientOnKillEvent();

	UFUNCTION(BlueprintImplementableEvent, Category = "MyEvents")
	void OnHitEvent();

	UFUNCTION(BlueprintImplementableEvent, Category = "MyEvents")
	void OnHittedEvent();

	UFUNCTION(BlueprintImplementableEvent, Category = "MyEvents")
	void OnKillEvent();

	/** 判断当前是否处于结算阶段（阻断所有输入和行为） */
	bool IsMatchEnded() const;

	/** 根级别禁用/启用玩家所有输入（移除/恢复 Enhanced Input 映射上下文） */
	UFUNCTION(BlueprintCallable, Category = "Input")
	void SetPlayerInputEnabled(bool bEnabled);

protected:
	bool bWeaponSwitchPending = false;
	EWeaponSlot PendingWeaponSlot = EWeaponSlot::Primary;

	bool isSprintHeld = false;
	bool isAimHeld = false;

	/** 存储角色默认的第一人称动画蓝图类，用于死亡/重生时重置 */
	TSubclassOf<UAnimInstance> DefaultFPAnimBlueprintClass;

	void SetCurrentWeaponSlot(EWeaponSlot NewSlot);
	void ApplyCurrentWeaponSlot(EWeaponSlot NewSlot);
	void HandleReplicatedWeaponSlot(EWeaponSlot Slot, AFPSDemoWeaponActor* PreviousWeapon, AFPSDemoWeaponActor* NewWeapon);

	AFPSDemoWeaponActor* GetWeaponInSlot(EWeaponSlot Slot) const;
	AFPSDemoWeaponActor*& GetWeaponSlotRef(EWeaponSlot Slot);
	void RemoveWeaponFromSlot(EWeaponSlot Slot);
	int32 GetWeaponCount() const;
	EWeaponSlot GetAlternateSlot(EWeaponSlot Slot) const;
	EWeaponSlot ConvertTargetSlotToWeaponSlot(EWeaponTargetSlot SlotType) const;
	void SwitchWeaponInternal();

	void ApplyMovementSpeed();
	void SetSprintingStateInternal(bool bNewSprinting, bool bFromReplication);
	void SetAimingStateInternal(bool bNewAiming, bool bFromReplication);

	void DropWeaponFromSlot(EWeaponSlot Slot);
	void DropAllWeaponsOnDeath();

	UFUNCTION()
	void OnRep_Sprinting();

	UFUNCTION()
	void OnRep_Aiming();

	UFUNCTION()
	void OnRep_PrimaryWeaponActor(AFPSDemoWeaponActor* PreviousWeapon);

	UFUNCTION()
	void OnRep_SecondaryWeaponActor(AFPSDemoWeaponActor* PreviousWeapon);

	UFUNCTION()
	virtual void OnRep_CurrentWeaponSlot(EWeaponSlot PreviousSlot);

	UFUNCTION()
	void OnRep_IsDead();

	UFUNCTION(Server, Reliable)
	void ServerSetSprinting(bool bNewSprinting);

	UFUNCTION(Server, Reliable)
	void ServerSetAiming(bool bNewAiming);

	UFUNCTION(Server, Reliable)
	void ServerSwitchWeapon();

	UFUNCTION()
	void HandleDeath(AController* Killer, bool bIsHeadShot);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastEnterRagdoll();

	UFUNCTION()
	void RespawnAfterDeath();
};