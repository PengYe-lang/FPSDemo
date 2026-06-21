#include "FPSDemoCharacter.h"
#include "FPSDemoWeaponActor.h"
#include "FPSDemoGameMode.h"
#include "FPSDemoGameState.h"

#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/DamageEvents.h"
#include "InputActionValue.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY(LogTemplateCharacter);

AFPSDemoCharacter::AFPSDemoCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize(55.f, 96.f);

	bReplicates = true;

	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCameraComponent->SetupAttachment(GetCapsuleComponent());
	FirstPersonCameraComponent->SetRelativeLocation(FVector(-10.f, 0.f, 60.f));
	FirstPersonCameraComponent->bUsePawnControlRotation = true;

	Mesh1P = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("CharacterMesh1P"));
	Mesh1P->SetOnlyOwnerSee(true);
	Mesh1P->SetupAttachment(FirstPersonCameraComponent);
	Mesh1P->bCastDynamicShadow = false;
	Mesh1P->CastShadow = false;
	Mesh1P->SetRelativeLocation(FVector(-30.f, 0.f, -150.f));
}

void AFPSDemoCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
	}

	if (USkeletalMeshComponent* BodyMesh = GetMesh())
	{
		if (BodyMesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			BodyMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		}

		BodyMesh->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	}

	if (Mesh1P)
	{
		Mesh1P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh1P->SetCollisionResponseToAllChannels(ECR_Ignore);

		// Store default FP anim blueprint class for death/respawn reset
		if (UAnimInstance* DefaultAnimInst = Mesh1P->GetAnimInstance())
		{
			DefaultFPAnimBlueprintClass = DefaultAnimInst->GetClass();
		}
		else
		{
			const AFPSDemoCharacter* CDO = GetClass()->GetDefaultObject<AFPSDemoCharacter>();
			if (CDO && CDO->Mesh1P)
			{
				if (UAnimInstance* CDOAnimInst = CDO->Mesh1P->GetAnimInstance())
				{
					DefaultFPAnimBlueprintClass = CDOAnimInst->GetClass();
					Mesh1P->SetAnimInstanceClass(DefaultFPAnimBlueprintClass);
				}
			}
		}
	}

	CurrentHP = MaxHP;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->MaxWalkSpeed = WalkSpeed;
	}

	ApplyMovementSpeed();

	if (HasAuthority())
	{
		auto SpawnAndEquip = [this](TSubclassOf<AFPSDemoWeaponActor> WeaponClass, EWeaponSlot Slot)
			{
				if (!WeaponClass)
				{
					return;
				}

				if (UWorld* World = GetWorld())
				{
					FActorSpawnParameters SpawnParams;
					SpawnParams.Owner = this;
					SpawnParams.Instigator = this;
					SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

					if (AFPSDemoWeaponActor* SpawnedWeapon = World->SpawnActor<AFPSDemoWeaponActor>(WeaponClass, SpawnParams))
					{
						if (!EquipWeaponActorInSlot(SpawnedWeapon, Slot))
						{
							SpawnedWeapon->Destroy();
						}
					}
				}
			};

		if (DefaultPrimaryWeaponClass)
		{
			SpawnAndEquip(DefaultPrimaryWeaponClass, EWeaponSlot::Primary);
		}

		if (DefaultWeaponClass)
		{
			SpawnAndEquip(DefaultWeaponClass, EWeaponSlot::Secondary);
		}

		if (PrimaryWeaponActor)
		{
			SetCurrentWeaponSlot(EWeaponSlot::Primary);
		}
		else if (SecondaryWeaponActor)
		{
			SetCurrentWeaponSlot(EWeaponSlot::Secondary);
		}
	}
}

void AFPSDemoCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason) {
	if (HasAuthority())
	{
		GetWorldTimerManager().ClearTimer(RespawnTimerHandle);
	}

	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (PC->IsLocalController())
		{
			if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
			{
				if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
					ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
				{
					if (WeaponMappingContext)
					{
						Subsystem->RemoveMappingContext(WeaponMappingContext);
					}
				}
			}
		}
	}

	Super::EndPlay(EndPlayReason);
}

void AFPSDemoCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AFPSDemoCharacter, Sprinting);
	DOREPLIFETIME(AFPSDemoCharacter, Aiming);
	DOREPLIFETIME(AFPSDemoCharacter, PrimaryWeaponActor);
	DOREPLIFETIME(AFPSDemoCharacter, SecondaryWeaponActor);
	DOREPLIFETIME(AFPSDemoCharacter, CurrentWeaponSlot);
	DOREPLIFETIME(AFPSDemoCharacter, CurrentHP);
	DOREPLIFETIME(AFPSDemoCharacter, bIsDead);
}

bool AFPSDemoCharacter::EquipWeaponActor(AFPSDemoWeaponActor* NewWeapon)
{
	if (!IsValid(NewWeapon))
	{
		return false;
	}

	const EWeaponSlot DesiredSlot = ConvertTargetSlotToWeaponSlot(NewWeapon->GetTargetSlot());
	return EquipWeaponActorInSlot(NewWeapon, DesiredSlot);
}

bool AFPSDemoCharacter::EquipWeaponActorInSlot(AFPSDemoWeaponActor* NewWeapon, EWeaponSlot Slot)
{
	if (!IsValid(NewWeapon))
	{
		return false;
	}

	if (Slot != ConvertTargetSlotToWeaponSlot(NewWeapon->GetTargetSlot()))
	{
		return false;
	}

	AFPSDemoWeaponActor*& SlotRef = GetWeaponSlotRef(Slot);
	const bool bSlotWasEmpty = (SlotRef == nullptr);

	if (SlotRef == NewWeapon)
	{
		return false;
	}

	if (SlotRef)
	{
		const bool bWasCurrent = (SlotRef == CurrentWeaponActor);
		SlotRef->DropWeapon();
		SlotRef = nullptr;

		if (bWasCurrent)
		{
			CurrentWeaponActor = nullptr;
		}
	}

	if (!NewWeapon->Equip(this))
	{
		return false;
	}

	SlotRef = NewWeapon;

	auto ShouldActivateNewSlot = [&](EWeaponSlot TargetSlot, bool bWasSlotEmpty) -> bool
		{
			if (!CurrentWeaponActor)
			{
				return true;
			}

			if (TargetSlot == CurrentWeaponSlot)
			{
				return true;
			}

			if (TargetSlot == EWeaponSlot::Primary && CurrentWeaponSlot == EWeaponSlot::Secondary)
			{
				return true;
			}

			return false;
		};

	const bool bShouldActivate = ShouldActivateNewSlot(Slot, bSlotWasEmpty);

	if (bShouldActivate)
	{
		SetCurrentWeaponSlot(Slot);
	}
	else
	{
		NewWeapon->DeactivateWeapon();
	}

	return true;
}

void AFPSDemoCharacter::SwitchWeapon()
{
	if (IsMatchEnded()) return;

	if (!HasAuthority())
	{
		ServerSwitchWeapon();
		return;
	}

	SwitchWeaponInternal();
}

void AFPSDemoCharacter::ServerSwitchWeapon_Implementation()
{
	SwitchWeaponInternal();
}

void AFPSDemoCharacter::SwitchWeaponInternal()
{
	if (bWeaponSwitchPending || GetWeaponCount() < 2 || !CurrentWeaponActor)
	{
		return;
	}

	const EWeaponSlot TargetSlot = GetAlternateSlot(CurrentWeaponSlot);
	AFPSDemoWeaponActor* TargetWeapon = GetWeaponInSlot(TargetSlot);
	if (!TargetWeapon || TargetWeapon == CurrentWeaponActor)
	{
		return;
	}

	CurrentWeaponActor->StopView();
	StopAim();
	StopSprint();

	CurrentWeaponActor->SetWeaponActionsLocked(true);

	SetCurrentWeaponSlot(TargetSlot);
}

void AFPSDemoCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			if (DefaultMappingContext)
			{
				Subsystem->AddMappingContext(DefaultMappingContext, 0);
			}
		}
	}
}

void AFPSDemoCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AFPSDemoCharacter::Move);
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AFPSDemoCharacter::Look);

		if (SprintAction)
		{
			EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Started, this, &AFPSDemoCharacter::Sprint);
			EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Completed, this, &AFPSDemoCharacter::StopSprint);
		}
		else
		{
			UE_LOG(LogTemplateCharacter, Warning, TEXT("SprintAction is not set on %s! Shift sprint will not work."), *GetNameSafe(this));
		}

		if (SwitchWeaponAction)
		{
			EnhancedInputComponent->BindAction(SwitchWeaponAction, ETriggerEvent::Started, this, &AFPSDemoCharacter::SwitchWeapon);
		}
	}
	else
	{
		UE_LOG(LogTemplateCharacter, Error, TEXT("'%s' requires Enhanced Input component."), *GetNameSafe(this));
	}

	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (PC->IsLocalController())
		{
			if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
			{
				if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
					ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
				{
					if (WeaponMappingContext)
					{
						Subsystem->AddMappingContext(WeaponMappingContext, /*Priority=*/1);
					}
				}
			}
		}
	}

	if (IsLocallyControlled())
	{
		auto TryBind = [](AFPSDemoWeaponActor* Weapon)
			{
				if (Weapon)
				{
					Weapon->TryBindInput();
				}
			};

		TryBind(PrimaryWeaponActor);
		TryBind(SecondaryWeaponActor);
	}
}

void AFPSDemoCharacter::Move(const FInputActionValue& Value)
{
	if (IsMatchEnded()) return;

	const FVector2D MovementVector = Value.Get<FVector2D>();

	if (Controller != nullptr)
	{
		AddMovementInput(GetActorForwardVector(), MovementVector.Y);
		AddMovementInput(GetActorRightVector(), MovementVector.X);
	}
}

void AFPSDemoCharacter::Look(const FInputActionValue& Value)
{
	if (IsMatchEnded()) return;

	const FVector2D LookAxisVector = Value.Get<FVector2D>();

	if (Controller != nullptr)
	{
		AddControllerYawInput(LookAxisVector.X);
		AddControllerPitchInput(LookAxisVector.Y);
	}
}

void AFPSDemoCharacter::Aim()
{
	if (IsMatchEnded()) return;

	SetAimingStateInternal(true, false);

	if (!HasAuthority())
	{
		ServerSetAiming(true);
	}
}

void AFPSDemoCharacter::StopAim()
{
	if (IsMatchEnded()) return;

	SetAimingStateInternal(false, false);

	if (!HasAuthority())
	{
		ServerSetAiming(false);
	}
}

// ============================================================================
// Sprint / Aim state machine (bidirectional with isSprintHeld / isAimHeld)
// Reference pattern: sprint cancels aim, aim cancels sprint.
// When one stops, it restores the other if the other's key is still held.
// ============================================================================

void AFPSDemoCharacter::Sprint()
{
	if (IsMatchEnded()) return;

	SetSprintingStateInternal(true, false);

	if (!HasAuthority())
	{
		ServerSetSprinting(true);
	}
}

void AFPSDemoCharacter::StopSprint()
{
	if (IsMatchEnded()) return;

	SetSprintingStateInternal(false, false);

	if (!HasAuthority())
	{
		ServerSetSprinting(false);
	}
}

void AFPSDemoCharacter::ServerSetSprinting_Implementation(bool bNewSprinting)
{
	if (bNewSprinting && !CanSprint)
	{
		return;
	}

	SetSprintingStateInternal(bNewSprinting, false);
}

void AFPSDemoCharacter::ServerSetAiming_Implementation(bool bNewAiming)
{
	if (bNewAiming && !CanAim)
	{
		return;
	}

	SetAimingStateInternal(bNewAiming, false);
}

void AFPSDemoCharacter::OnRep_Sprinting()
{
	SetSprintingStateInternal(Sprinting, true);
}

void AFPSDemoCharacter::OnRep_Aiming()
{
	SetAimingStateInternal(Aiming, true);
}

void AFPSDemoCharacter::SetSprintingStateInternal(bool bNewSprinting, bool bFromReplication)
{
	isSprintHeld = bNewSprinting;

	if (!bFromReplication && Sprinting == bNewSprinting)
	{
		return;
	}

	if (!bFromReplication)
	{
		Sprinting = isSprintHeld;
	}

	if (bNewSprinting)
	{
		// Sprint cancels aiming
		Aiming = false;
	}
	else
	{
		// Restore aim state if aim key is still held
		CanAim = true;
		Aiming = isAimHeld;
	}

	ApplyMovementSpeed();
}

void AFPSDemoCharacter::SetAimingStateInternal(bool bNewAiming, bool bFromReplication)
{
	isAimHeld = bNewAiming;

	if (!bFromReplication && Aiming == bNewAiming)
	{
		return;
	}

	if (!bFromReplication)
	{
		Aiming = isAimHeld;
	}

	if (bNewAiming)
	{
		// Aim cancels sprinting
		Sprinting = false;
	}
	else
	{
		// Restore sprint state if sprint key is still held
		CanSprint = true;
		Sprinting = isSprintHeld;
	}

	ApplyMovementSpeed();
}

void AFPSDemoCharacter::TryResumeSprint()
{
	// Called by weapon system when CanSprint is restored after fire/reload.
	// The actual sprint state restore is handled by SetAimingStateInternal
	// via Sprinting = isSprintHeld. This is a compatibility stub.
}

void AFPSDemoCharacter::ResetFirstPersonAnimBP()
{
	if (!Mesh1P || !DefaultFPAnimBlueprintClass)
	{
		return;
	}
	Mesh1P->SetAnimInstanceClass(DefaultFPAnimBlueprintClass);
}

void AFPSDemoCharacter::ApplyMovementSpeed()
{
	float TargetSpeed = WalkSpeed;

	if (Aiming)
	{
		TargetSpeed = AimSpeed;
	}
	else if (Sprinting)
	{
		TargetSpeed = SprintSpeed;
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		if (!FMath::IsNearlyEqual(MoveComp->MaxWalkSpeed, TargetSpeed))
		{
			MoveComp->MaxWalkSpeed = TargetSpeed;
		}
	}
}

void AFPSDemoCharacter::SetCurrentWeaponSlot(EWeaponSlot NewSlot)
{
	if (!HasAuthority())
	{
		return;
	}

	ApplyCurrentWeaponSlot(NewSlot);
}

void AFPSDemoCharacter::ApplyCurrentWeaponSlot(EWeaponSlot NewSlot)
{
	if (CurrentWeaponSlot == NewSlot && CurrentWeaponActor == GetWeaponInSlot(NewSlot))
	{
		if (CurrentWeaponActor && !CurrentWeaponActor->IsActiveWeapon())
		{
			CurrentWeaponActor->ActivateWeapon();
		}

		// Network safety net: ensure ABP is correctly applied even if weapon already active
		if (!HasAuthority() && CurrentWeaponActor && CurrentWeaponActor->IsActiveWeapon())
		{
			CurrentWeaponActor->ApplyAnimBlueprints();
		}
		return;
	}

	if (CurrentWeaponActor)
	{
		CurrentWeaponActor->DeactivateWeapon();
	}

	CurrentWeaponSlot = NewSlot;
	CurrentWeaponActor = GetWeaponInSlot(NewSlot);

	if (CurrentWeaponActor)
	{
		CurrentWeaponActor->ActivateWeapon();
	}

	if (!HasAuthority() && CurrentWeaponActor && CurrentWeaponActor->IsActiveWeapon())
	{
		CurrentWeaponActor->ApplyAnimBlueprints();
	}
}

void AFPSDemoCharacter::HandleReplicatedWeaponSlot(EWeaponSlot Slot, AFPSDemoWeaponActor* PreviousWeapon, AFPSDemoWeaponActor* NewWeapon)
{
	if (PreviousWeapon && PreviousWeapon != CurrentWeaponActor)
	{
		PreviousWeapon->DeactivateWeapon();
	}

	if (Slot == CurrentWeaponSlot)
	{
		CurrentWeaponActor = NewWeapon;
		if (CurrentWeaponActor)
		{
			CurrentWeaponActor->ActivateWeapon();
			if (!HasAuthority() && CurrentWeaponActor->IsActiveWeapon())
			{
				CurrentWeaponActor->ApplyAnimBlueprints();
			}
		}
	}
	else if (NewWeapon)
	{
		NewWeapon->DeactivateWeapon();
	}
}

AFPSDemoWeaponActor* AFPSDemoCharacter::GetWeaponInSlot(EWeaponSlot Slot) const
{
	return (Slot == EWeaponSlot::Primary) ? PrimaryWeaponActor : SecondaryWeaponActor;
}

AFPSDemoWeaponActor*& AFPSDemoCharacter::GetWeaponSlotRef(EWeaponSlot Slot)
{
	return (Slot == EWeaponSlot::Primary) ? PrimaryWeaponActor : SecondaryWeaponActor;
}

void AFPSDemoCharacter::RemoveWeaponFromSlot(EWeaponSlot Slot)
{
	AFPSDemoWeaponActor*& SlotRef = GetWeaponSlotRef(Slot);
	if (SlotRef)
	{
		SlotRef = nullptr;
	}
}

int32 AFPSDemoCharacter::GetWeaponCount() const
{
	int32 Count = 0;
	Count += PrimaryWeaponActor ? 1 : 0;
	Count += SecondaryWeaponActor ? 1 : 0;
	return Count;
}

EWeaponSlot AFPSDemoCharacter::GetAlternateSlot(EWeaponSlot Slot) const
{
	return (Slot == EWeaponSlot::Primary) ? EWeaponSlot::Secondary : EWeaponSlot::Primary;
}

bool AFPSDemoCharacter::CanEquipWeaponInSlot(EWeaponTargetSlot SlotType, const AFPSDemoWeaponActor* Weapon) const
{
	const AFPSDemoWeaponActor* SlotWeapon =
		(SlotType == EWeaponTargetSlot::Primary) ? PrimaryWeaponActor : SecondaryWeaponActor;

	return SlotWeapon == nullptr || SlotWeapon == Weapon;
}

EWeaponSlot AFPSDemoCharacter::ConvertTargetSlotToWeaponSlot(EWeaponTargetSlot SlotType) const
{
	return (SlotType == EWeaponTargetSlot::Primary)
		? EWeaponSlot::Primary
		: EWeaponSlot::Secondary;
}

void AFPSDemoCharacter::OnRep_PrimaryWeaponActor(AFPSDemoWeaponActor* PreviousWeapon)
{
	HandleReplicatedWeaponSlot(EWeaponSlot::Primary, PreviousWeapon, PrimaryWeaponActor);
}

void AFPSDemoCharacter::OnRep_SecondaryWeaponActor(AFPSDemoWeaponActor* PreviousWeapon)
{
	HandleReplicatedWeaponSlot(EWeaponSlot::Secondary, PreviousWeapon, SecondaryWeaponActor);
}

void AFPSDemoCharacter::OnRep_CurrentWeaponSlot(EWeaponSlot PreviousSlot)
{
	ApplyCurrentWeaponSlot(CurrentWeaponSlot);
	if (PreviousSlot != CurrentWeaponSlot)
	{
		if (AFPSDemoWeaponActor* PrevWeapon = GetWeaponInSlot(PreviousSlot))
		{
			PrevWeapon->DeactivateWeapon();
		}
	}
}

float AFPSDemoCharacter::TakeDamage(
	float DamageAmount,
	const FDamageEvent& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser
)
{
	if (!HasAuthority() || DamageAmount <= 0.f || bIsDead)
	{
		return 0.f;
	}

	float FinalDamage = DamageAmount;
	bool bIsHeadShot = false;

	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent* PointDamage = static_cast<const FPointDamageEvent*>(&DamageEvent);
		const FName HitBone = PointDamage->HitInfo.BoneName;

		bIsHeadShot =
			HitBone == TEXT("head") ||
			HitBone == TEXT("Head") ||
			HitBone == TEXT("neck_01");

		if (bIsHeadShot)
		{
			FinalDamage *= 2.0f;
		}
	}

	const float OldHP = CurrentHP;
	CurrentHP = FMath::Clamp(CurrentHP - FinalDamage, 0.f, MaxHP);

	const bool bActuallyDamaged = CurrentHP < OldHP;

	if (bActuallyDamaged)
	{
		ClientOnHittedEvent();

		if (EventInstigator)
		{
			if (AFPSDemoCharacter* AttackerCharacter = Cast<AFPSDemoCharacter>(EventInstigator->GetPawn()))
			{
				AttackerCharacter->ClientOnHitEvent();
			}
		}
	}

	if (bActuallyDamaged && CurrentHP <= 0.f)
	{
		if (EventInstigator)
		{
			if (AFPSDemoCharacter* AttackerCharacter = Cast<AFPSDemoCharacter>(EventInstigator->GetPawn()))
			{
				AttackerCharacter->ClientOnKillEvent();
			}
		}

		HandleDeath(EventInstigator, bIsHeadShot);
	}

	return bActuallyDamaged ? FinalDamage : 0.f;
}

void AFPSDemoCharacter::DropWeaponFromSlot(EWeaponSlot Slot)
{
	if (AFPSDemoWeaponActor* Weapon = GetWeaponInSlot(Slot))
	{
		if (Weapon == CurrentWeaponActor)
		{
			Weapon->StopView();
			CurrentWeaponActor = nullptr;
		}

		Weapon->DropWeapon();
		RemoveWeaponFromSlot(Slot);
	}
}

void AFPSDemoCharacter::DropAllWeaponsOnDeath()
{
	DropWeaponFromSlot(EWeaponSlot::Primary);
	DropWeaponFromSlot(EWeaponSlot::Secondary);

	bWeaponSwitchPending = false;
	PendingWeaponSlot = CurrentWeaponSlot = EWeaponSlot::Primary;

	UpdateOverlaps();
}

void AFPSDemoCharacter::HandleDeath(AController* Killer, bool bIsHeadShot)
{
	if (bIsDead)
	{
		return;
	}

	if (HasAuthority())
	{
		CachedController = Controller;
		GetWorldTimerManager().ClearTimer(RespawnTimerHandle);

		if (AFPSDemoGameMode* GM = GetWorld()->GetAuthGameMode<AFPSDemoGameMode>())
		{
			GM->NotifyPlayerKilled(this, Killer, bIsHeadShot);
		}
	}

	bIsDead = true;
	OnRep_IsDead();

	MulticastEnterRagdoll();

	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(
			RespawnTimerHandle,
			this,
			&AFPSDemoCharacter::RespawnAfterDeath,
			RespawnDelay,
			false);
	}
}

void AFPSDemoCharacter::MulticastEnterRagdoll_Implementation()
{
	USkeletalMeshComponent* FullBodyMesh = GetMesh();

	if (!FullBodyMesh)
	{
		UE_LOG(LogTemplateCharacter, Warning, TEXT("No full-body mesh to ragdoll."));
		return;
	}

	FullBodyMesh->SetCollisionProfileName(TEXT("Ragdoll"));
	FullBodyMesh->SetAllBodiesSimulatePhysics(true);
	FullBodyMesh->SetAllBodiesPhysicsBlendWeight(1.0f);
	FullBodyMesh->SetSimulatePhysics(true);
	FullBodyMesh->WakeAllRigidBodies();
	FullBodyMesh->bBlendPhysics = true;
	FullBodyMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);

	FullBodyMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	FullBodyMesh->SetCollisionObjectType(ECC_PhysicsBody);
	FullBodyMesh->SetCollisionResponseToAllChannels(ECR_Block);
	FullBodyMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	if (Mesh1P)
	{
		Mesh1P->SetVisibility(false, true);
	}
}

void AFPSDemoCharacter::OnRep_IsDead()
{
	// Called on BOTH server and client - both sides clean up weapon references
	DropAllWeaponsOnDeath();

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->DisableMovement();
	}

	StopAim();
	StopSprint();

	DetachFromControllerPendingDestroy();

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void AFPSDemoCharacter::RespawnAfterDeath()
{
	if (!HasAuthority())
	{
		return;
	}

	// 结算阶段不再重生
	if (IsMatchEnded())
	{
		Destroy();
		return;
	}

	if (!CachedController.IsValid())
	{
		Destroy();
		return;
	}

	if (AGameModeBase* GM = GetWorld()->GetAuthGameMode())
	{
		CachedController->UnPossess();
		GM->RestartPlayer(CachedController.Get());
	}

	Destroy();
}

void AFPSDemoCharacter::HandleActiveWeaponOutOfAmmo(AFPSDemoWeaponActor* DepletedWeapon)
{
}

bool AFPSDemoCharacter::IsMatchEnded() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const AFPSDemoGameState* GS = World->GetGameState<AFPSDemoGameState>())
		{
			return GS->GetMatchPhase() == EMatchPhase::Ended;
		}
	}
	return false;
}

void AFPSDemoCharacter::SetPlayerInputEnabled(bool bEnabled)
{
	APlayerController* PC = Cast<APlayerController>(Controller);
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	ULocalPlayer* LocalPlayer = PC->GetLocalPlayer();
	if (!LocalPlayer)
	{
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer);
	if (!Subsystem)
	{
		return;
	}

	if (bEnabled)
	{
		if (DefaultMappingContext)
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}
		if (WeaponMappingContext)
		{
			Subsystem->AddMappingContext(WeaponMappingContext, 1);
		}
	}
	else
	{
		if (DefaultMappingContext)
		{
			Subsystem->RemoveMappingContext(DefaultMappingContext);
		}
		if (WeaponMappingContext)
		{
			Subsystem->RemoveMappingContext(WeaponMappingContext);
		}
	}
}

void AFPSDemoCharacter::ClientOnHitEvent_Implementation()
{
	if (IsLocallyControlled())
	{
		OnHitEvent();
	}
}

void AFPSDemoCharacter::ClientOnHittedEvent_Implementation()
{
	if (IsLocallyControlled())
	{
		OnHittedEvent();
	}
}

void AFPSDemoCharacter::ClientOnKillEvent_Implementation()
{
	if (IsLocallyControlled())
	{
		OnKillEvent();
	}
}
