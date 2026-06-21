#include "FPSDemoWeaponActor.h"
#include "FPSDemoCharacter.h"
#include "FPSDemoPickUpComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Animation/AnimInstance.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "FPSDemoWeaponData.h"

AFPSDemoWeaponActor::AFPSDemoWeaponActor()
{

	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	WeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponMesh"));
	WeaponMeshStatic = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponMeshStatic"));
	PickupComponent = CreateDefaultSubobject<UFPSDemoPickUpComponent>(TEXT("WeaponPickupComponent"));

	if (WeaponMesh)
	{
		WeaponMesh->SetupAttachment(Root);
	}

	if (WeaponMeshStatic)
	{
		WeaponMeshStatic->SetupAttachment(Root);
	}

	if (PickupComponent)
	{
		PickupComponent->SetupAttachment(WeaponMeshStatic);
	}

	if (WeaponMeshStatic)
	{
		WeaponMeshStatic->SetIsReplicated(true);
		WeaponMeshStatic->bReplicatePhysicsToAutonomousProxy = true;
	}
}

void AFPSDemoWeaponActor::BeginPlay()
{
	Super::BeginPlay();
	ApplyWeaponData();
	CacheMagazineReverseMesh();
	CacheAimSocket();
	SetStaticMeshComponentsOwnerVisibility();

	if (MagazineReverseMesh)
	{
		MagazineReverseMesh->SetVisibility(false, true);
	}

	if (!bIsEquipped && WeaponMeshStatic)
	{
		ApplyDroppedPhysicsState();
	}

	if (HasAuthority())
	{
		CurrentAmmo = MaxAmmo;
		TotalAmmo = DefaultMagazineNum * MaxAmmo;
		BroadcastAmmoChanged();
		ForceNetUpdate();
	}

	if (HasAuthority() && !bIsEquipped)
	{
		ScheduleAutoDestroy();
	}
}

void AFPSDemoWeaponActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindInput();
	OwningCharacter = nullptr;

	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(ServerAutoFireTimerHandle);
		TM.ClearTimer(ServerReloadTimerHandle);
		TM.ClearTimer(PickupReactivateHandle);
		TM.ClearTimer(WeaponReadyDelayTimerHandle);
		TM.ClearTimer(AutoDestroyTimerHandle);
		TM.ClearTimer(ClientAutoFireTimerHandle);
	}

	UnbindInput();
	StopActiveSound();

	OnWeaponReady.Clear();
	ReloadMontageEndedDelegate.Unbind();
	ViewMontageEndedDelegate.Unbind();
	FireMontageEndedDelegate.Unbind();
	Super::EndPlay(EndPlayReason);
}

void AFPSDemoWeaponActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AFPSDemoWeaponActor, CurrentAmmo);
	DOREPLIFETIME(AFPSDemoWeaponActor, TotalAmmo);
	DOREPLIFETIME(AFPSDemoWeaponActor, bIsEquipped);
	DOREPLIFETIME(AFPSDemoWeaponActor, bIsActiveWeapon);
	DOREPLIFETIME(AFPSDemoWeaponActor, OwningCharacter);
}

bool AFPSDemoWeaponActor::Equip(AFPSDemoCharacter* TargetCharacter)
{
	if (HasAuthority())
	{
		return HandleServerEquip(TargetCharacter);
	}
	else
	{
		ServerEquip(TargetCharacter);
		return CanEquip(TargetCharacter);
	}
}

void AFPSDemoWeaponActor::HandlePickupComponentPostEquip()
{
	if (WeaponMeshStatic)
	{
		WeaponMeshStatic->SetSimulatePhysics(false);
		WeaponMeshStatic->SetCollisionProfileName(TEXT("NoCollision"));
	}

	EnablePickupComponent(false);
}

void AFPSDemoWeaponActor::EnablePickupComponent(bool bEnable)
{
	if (!PickupComponent)
	{
		return;
	}

	bPickupComponentDisabled = !bEnable;

	if (bEnable)
	{
		PickupComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		PickupComponent->SetGenerateOverlapEvents(true);
	}
	else
	{
		PickupComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PickupComponent->SetGenerateOverlapEvents(false);
	}
}

void AFPSDemoWeaponActor::ActivateWeapon()
{
	if (HasAuthority())
	{
		HandleServerActivateWeapon();
	}
	else
	{
		ServerActivateWeapon();
	}
}

void AFPSDemoWeaponActor::DeactivateWeapon()
{
	if (HasAuthority())
	{
		HandleServerDeactivateWeapon();
	}
	else
	{
		ServerDeactivateWeapon();
	}
}

void AFPSDemoWeaponActor::DropWeapon()
{
	if (HasAuthority())
	{
		HandleServerDropWeapon();
	}
	else
	{
		ServerDropWeapon();
	}
}

void AFPSDemoWeaponActor::BindInput()
{
	if (bIsPreviewInstance || !OwningCharacter || !bIsActiveWeapon)
	{
		return;
	}

	if (!OwningCharacter->IsLocallyControlled())
	{
		return;
	}

	if (APlayerController* PC = Cast<APlayerController>(OwningCharacter->GetController()))
	{
		if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PC->InputComponent))
		{
			CachedInputComponent = EnhancedInputComponent;

			if (FireAction)
			{
				FEnhancedInputActionEventBinding& PressBinding = EnhancedInputComponent->BindAction(
					FireAction, ETriggerEvent::Started, this, &AFPSDemoWeaponActor::OnFirePressed);
				FirePressedBinding = &PressBinding;

				FEnhancedInputActionEventBinding& ReleaseBinding = EnhancedInputComponent->BindAction(
					FireAction, ETriggerEvent::Completed, this, &AFPSDemoWeaponActor::OnFireReleased);
				FireReleasedBinding = &ReleaseBinding;
			}

			if (ReloadAction)
			{
				FEnhancedInputActionEventBinding& Binding = EnhancedInputComponent->BindAction(
					ReloadAction, ETriggerEvent::Started, this, &AFPSDemoWeaponActor::Reload);
				ReloadBinding = &Binding;
			}
		}
	}
}

void AFPSDemoWeaponActor::UnbindInput()
{
	if (!CachedInputComponent)
	{
		return;
	}

	if (FirePressedBinding)
	{
		CachedInputComponent->RemoveBinding(*FirePressedBinding);
		FirePressedBinding = nullptr;
	}

	if (FireReleasedBinding)
	{
		CachedInputComponent->RemoveBinding(*FireReleasedBinding);
		FireReleasedBinding = nullptr;
	}

	if (ReloadBinding)
	{
		CachedInputComponent->RemoveBinding(*ReloadBinding);
		ReloadBinding = nullptr;
	}

	CachedInputComponent = nullptr;
}

void AFPSDemoWeaponActor::OnFirePressed()
{
	if (!CanLocalRequestFire())
	{
		return;
	}

	bFireInputHeld = true;
	Fire();
}

void AFPSDemoWeaponActor::OnFireReleased()
{
	bFireInputHeld = false;

	if (!OwningCharacter)
	{
		return;
	}

	StopFire();
}

void AFPSDemoWeaponActor::Unholster()
{
	if (bIsPreviewInstance || !OwningCharacter)
	{
		return;
	}

	if (OwningCharacter->Reloading)
	{
		OwningCharacter->Reloading = false;
		OwningCharacter->CanAim = false;
		OwningCharacter->Aiming = false;
	}

	PlayFPCharacterAndWeaponMontage(C_UnholsterAnimation, W_UnholsterAnimation);
	PlaySound(UnholsterSound);
}

void AFPSDemoWeaponActor::Fire()
{
	if (!CanLocalRequestFire())
	{
		return;
	}

	if (HasAuthority())
	{
		HandleServerStartFire();
	}
	else
	{
		ServerStartFire();
	}
}

void AFPSDemoWeaponActor::StopFire() {
	if (HasAuthority())
	{
		HandleServerStopFire();
	}
	else
	{
		ServerStopFire();
	}
}

void AFPSDemoWeaponActor::Reload()
{
	if (!CanLocalRequestReload())
	{
		return;
	}

	if (HasAuthority())
	{
		HandleServerReloadRequest();
	}
	else
	{
		ServerReload();
	}
}

void AFPSDemoWeaponActor::OnFireMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != C_FireAnimation && Montage != C_FireAimedAnimation)
	{
		return;
	}

	HandleFireFinished();
}

void AFPSDemoWeaponActor::OnReloadMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != C_ReloadAnimation)
	{
		return;
	}

	if (bInterrupted)
	{
		HandleReloadFinished();
	}
}

void AFPSDemoWeaponActor::OnViewMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != C_ViewAnimation)
	{
		return;
	}

	HandleViewFinished();
}

void AFPSDemoWeaponActor::HandleFireFinished()
{
	if (OwningCharacter)
	{
		OwningCharacter->CanSprint = true;
	}

	if (!HasAuthority())
	{
		NotifyWeaponReady();
		return;
	}

	// Only AI uses OnWeaponReady, and only after reload. FireFinished should NOT trigger it.
}

void AFPSDemoWeaponActor::HandleReloadFinished()
{
	if (!OwningCharacter)
	{
		return;
	}

	OwningCharacter->Reloading = false;
	OwningCharacter->CanAim = true;

	if (MagazineReverseMesh)
	{
		MagazineReverseMesh->SetVisibility(false, true);
	}
}

void AFPSDemoWeaponActor::RefillAmmo()
{
	if (!HasAuthority())
	{
		return;
	}

	int NeededAmmo = MaxAmmo - CurrentAmmo;

	if (TotalAmmo < NeededAmmo) {
		NeededAmmo = TotalAmmo;
	}

	TotalAmmo -= NeededAmmo;
	CurrentAmmo += NeededAmmo;

	BroadcastAmmoChanged();
	ForceNetUpdate();
}

void AFPSDemoWeaponActor::HandleViewFinished()
{
	if (OwningCharacter)
	{
		OwningCharacter->Viewing = false;
	}
}

void AFPSDemoWeaponActor::StopView()
{
	if (!OwningCharacter)
	{
		return;
	}

	UAnimInstance* CharAnim = OwningCharacter->GetMesh1P() ? OwningCharacter->GetMesh1P()->GetAnimInstance() : nullptr;

	if (!CharAnim || !C_ViewAnimation)
	{
		return;
	}

	if (!CharAnim->Montage_IsPlaying(C_ViewAnimation))
	{
		return;
	}

	CharAnim->StopAllMontages(0.2f);
	StopActiveSound();

	HandleViewFinished();
}

float AFPSDemoWeaponActor::PlayFPCharacterAndWeaponMontage(UAnimMontage* CharacterMontage, UAnimMontage* WeaponMontage)
{
	if (bIsPreviewInstance || !OwningCharacter || !bIsEquipped)
	{
		bSkipNextSound = true;
		return 0.f;
	}

	UAnimInstance* CharAnim = OwningCharacter->GetMesh1P() ? OwningCharacter->GetMesh1P()->GetAnimInstance() : nullptr;
	UAnimInstance* WeaponAnim = WeaponMesh ? WeaponMesh->GetAnimInstance() : nullptr;
	float MaxDuration = 0.f;

	const bool bIsFireCharacterMontage =
		CharacterMontage &&
		(CharacterMontage == C_FireAnimation || CharacterMontage == C_FireAimedAnimation);

	const bool bIsFireWeaponMontage =
		WeaponMontage && (WeaponMontage == W_FireAnimation);

	const bool bShouldPlayCharacter =
		CharacterMontage && CharAnim &&
		(!CharAnim->Montage_IsPlaying(CharacterMontage) || bIsFireCharacterMontage);

	const bool bShouldPlayWeapon =
		WeaponMontage && WeaponAnim &&
		(!WeaponAnim->Montage_IsPlaying(WeaponMontage) || bIsFireWeaponMontage);

	if (!bShouldPlayCharacter && !bShouldPlayWeapon)
	{
		bSkipNextSound = true;
		return 0.f;
	}

	bSkipNextSound = false;
	StopActiveSound();

	if (bShouldPlayCharacter && CharAnim)
	{
		const float Played = CharAnim->Montage_Play(CharacterMontage, 1.f);
		MaxDuration = FMath::Max(MaxDuration, Played);

		if (CharacterMontage == C_FireAnimation || CharacterMontage == C_FireAimedAnimation)
		{
			FireMontageEndedDelegate.Unbind();
			FireMontageEndedDelegate.BindUObject(this, &AFPSDemoWeaponActor::OnFireMontageEnded);
			CharAnim->Montage_SetEndDelegate(FireMontageEndedDelegate, CharacterMontage);
		}

		if (CharacterMontage == C_ReloadAnimation)
		{
			ReloadMontageEndedDelegate.Unbind();
			ReloadMontageEndedDelegate.BindUObject(this, &AFPSDemoWeaponActor::OnReloadMontageEnded);
			CharAnim->Montage_SetEndDelegate(ReloadMontageEndedDelegate, CharacterMontage);
		}

		if (!bShouldPlayWeapon && WeaponAnim)
		{
			WeaponAnim->StopAllMontages(0.2f);
		}
	}

	if (bShouldPlayWeapon && WeaponAnim)
	{
		const float Played = WeaponAnim->Montage_Play(WeaponMontage, 1.f);
		MaxDuration = FMath::Max(MaxDuration, Played);
	}

	return MaxDuration;
}

void AFPSDemoWeaponActor::PlayTPCharacterMontage(UAnimMontage* CharacterMontage)
{
	if (bIsPreviewInstance || !OwningCharacter || !bIsEquipped)
	{
		return;
	}

	UAnimInstance* CharAnim = OwningCharacter->GetMesh() ? OwningCharacter->GetMesh()->GetAnimInstance() : nullptr;

	const bool bIsFireCharacterMontage = CharacterMontage && (CharacterMontage == TP_FireAnimation);

	const bool bShouldPlayCharacter = CharacterMontage && CharAnim && (!CharAnim->Montage_IsPlaying(CharacterMontage) || bIsFireCharacterMontage);

	if (!bShouldPlayCharacter)
	{
		return;
	}

	CharAnim->Montage_Play(CharacterMontage, 1.f);
}

void AFPSDemoWeaponActor::PlaySound(USoundBase* SoundToPlay)
{
	if (bIsPreviewInstance || !SoundToPlay || !OwningCharacter)
	{
		return;
	}

	if (bSkipNextSound)
	{
		bSkipNextSound = false;
		return;
	}

	StopActiveSound();

	if (UAudioComponent* NewAudioComponent = UGameplayStatics::SpawnSoundAtLocation(
		this,
		SoundToPlay,
		OwningCharacter->GetActorLocation()))
	{
		ActiveAudioComponent = NewAudioComponent;
	}
}

void AFPSDemoWeaponActor::StopActiveSound()
{
	if (ActiveAudioComponent.IsValid())
	{
		if (ActiveAudioComponent->GetSound() == FireSound)
		{
			return;
		}

		ActiveAudioComponent->Stop();
	}

	ActiveAudioComponent = nullptr;
}

void AFPSDemoWeaponActor::CacheMagazineReverseMesh()
{
	if (MagazineReverseMesh || !WeaponMesh)
	{
		return;
	}

	TArray<USceneComponent*> ChildComponents;
	WeaponMesh->GetChildrenComponents(true, ChildComponents);

	const FName TargetName(TEXT("Magazine_Reverse"));

	for (USceneComponent* Child : ChildComponents)
	{
		if (!Child)
		{
			continue;
		}

		if (Child->GetFName() == TargetName)
		{
			if (UStaticMeshComponent* StaticChild = Cast<UStaticMeshComponent>(Child))
			{
				MagazineReverseMesh = StaticChild;
				break;
			}
		}
	}
}

void AFPSDemoWeaponActor::CacheAimSocket()
{
	if (AimSocketComponent || !WeaponMesh)
	{
		return;
	}

	TArray<USceneComponent*> ChildComponents;
	WeaponMesh->GetChildrenComponents(true, ChildComponents);

	const FName TargetName(TEXT("AimSocket"));

	for (USceneComponent* Child : ChildComponents)
	{
		if (!Child)
		{
			continue;
		}

		if (Child->GetFName() == TargetName)
		{
			AimSocketComponent = Child;
			break;
		}
	}
}

void AFPSDemoWeaponActor::SetStaticMeshComponentsOwnerVisibility()
{
	if (!WeaponMesh || !WeaponMeshStatic)
	{
		return;
	}

	TArray<USceneComponent*> FPChildren;
	WeaponMesh->GetChildrenComponents(true, FPChildren);

	for (USceneComponent* Child : FPChildren)
	{
		if (!Child) continue;

		if (UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Child))
		{
			StaticMesh->SetOnlyOwnerSee(true);
		}
	}

	TArray<USceneComponent*> TPChildren;
	WeaponMeshStatic->GetChildrenComponents(true, TPChildren);

	for (USceneComponent* Child : TPChildren)
	{
		if (!Child) continue;

		if (UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Child))
		{
			StaticMesh->SetOwnerNoSee(true);
		}
	}
}

void AFPSDemoWeaponActor::SetStaticMeshComponentsVisibility(bool visible)
{
	if (!WeaponMesh || !WeaponMeshStatic)
	{
		return;
	}

	TArray<USceneComponent*> FPChildren;
	WeaponMesh->GetChildrenComponents(true, FPChildren);

	for (USceneComponent* Child : FPChildren)
	{
		if (!Child) continue;

		if (UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Child))
		{
			if (StaticMesh == MagazineReverseMesh && visible) {
				continue;
			}

			StaticMesh->SetVisibility(visible);
		}
	}

	TArray<USceneComponent*> TPChildren;
	WeaponMeshStatic->GetChildrenComponents(true, TPChildren);

	for (USceneComponent* Child : TPChildren)
	{
		if (!Child) continue;

		if (UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Child))
		{
			StaticMesh->SetVisibility(visible);
		}
	}
}

void AFPSDemoWeaponActor::SetWeaponActionsLocked(bool bLocked)
{
	if (bWeaponActionsLocked == bLocked)
	{
		return;
	}

	bWeaponActionsLocked = bLocked;

	if (bWeaponActionsLocked)
	{
		bFireInputHeld = false;

		if (OwningCharacter)
		{
			StopFire();
		}
	}
}

bool AFPSDemoWeaponActor::AreWeaponActionsLocked() const
{
	return bWeaponActionsLocked;
}

bool AFPSDemoWeaponActor::IsAutoFireActive() const
{
	return GetWorld() && GetWorldTimerManager().IsTimerActive(ServerAutoFireTimerHandle);
}

bool AFPSDemoWeaponActor::CanLocalRequestFire() const
{
	if (bWeaponActionsLocked || bIsPreviewInstance || !OwningCharacter || !bIsActiveWeapon)
	{
		return false;
	}

	if (!OwningCharacter->IsLocallyControlled() && !HasAuthority())
	{
		return false;
	}

	return true;
}

bool AFPSDemoWeaponActor::CanLocalRequestReload() const
{
	if (bWeaponActionsLocked || bIsPreviewInstance || !OwningCharacter || !bIsActiveWeapon)
	{
		return false;
	}

	if (!OwningCharacter->IsLocallyControlled() && !HasAuthority())
	{
		return false;
	}

	if (CurrentAmmo >= MaxAmmo)
	{
		return false;
	}

	if (TotalAmmo <= 0)
	{
		return false;
	}

	return true;
}

bool AFPSDemoWeaponActor::CanServerFire() const
{
	if (!OwningCharacter || !bIsActiveWeapon || bWeaponActionsLocked)
	{
		return false;
	}

	if (OwningCharacter->Reloading)
	{
		return false;
	}

	if (CurrentAmmo <= 0)
	{
		return false;
	}

	return true;
}

bool AFPSDemoWeaponActor::CanServerReload() const
{
	if (!OwningCharacter || bWeaponActionsLocked || !bIsActiveWeapon)
	{
		return false;
	}

	if (OwningCharacter->Reloading)
	{
		return false;
	}

	if (CurrentAmmo >= MaxAmmo)
	{
		return false;
	}

	if (TotalAmmo <= 0) {
		return  false;
	}

	return true;
}

bool AFPSDemoWeaponActor::HandleServerEquip(AFPSDemoCharacter* TargetCharacter)
{
	if (bIsPreviewInstance || !IsValid(TargetCharacter))
	{
		return false;
	}

	if (!TargetCharacter->CanEquipWeaponInSlot(TargetSlot, this))
	{
		return false;
	}

	OwningCharacter = TargetCharacter;
	OnRep_OwningCharacter(nullptr);

	HandlePickupComponentPostEquip();
	bIsEquipped = true;
	OnRep_IsEquipped();

	bIsActiveWeapon = false;
	OnRep_IsActiveWeapon();

	BindInput();

	return true;
}

bool AFPSDemoWeaponActor::CanEquip(AFPSDemoCharacter* TargetCharacter) const
{
	if (bIsPreviewInstance || !IsValid(TargetCharacter))
	{
		return false;
	}

	if (!TargetCharacter->CanEquipWeaponInSlot(TargetSlot, this))
	{
		return false;
	}

	USkeletalMeshComponent* Mesh = TargetCharacter->GetMesh();
	USkeletalMeshComponent* Mesh1P = TargetCharacter->GetMesh1P();

	if (!Mesh1P || !Mesh)
	{
		return false;
	}

	return true;
}

void AFPSDemoWeaponActor::HandleServerActivateWeapon()
{
	if (!OwningCharacter || bIsPreviewInstance)
	{
		return;
	}

	if (!bIsEquipped)
	{
		bIsEquipped = true;
		OnRep_IsEquipped();
	}

	bIsActiveWeapon = true;
	OnRep_IsActiveWeapon();
}

void AFPSDemoWeaponActor::HandleServerDeactivateWeapon()
{
	if (!OwningCharacter || bIsPreviewInstance)
	{
		return;
	}

	bIsActiveWeapon = false;
	OnRep_IsActiveWeapon();
}

void AFPSDemoWeaponActor::HandleServerDropWeapon()
{
	if (!bIsEquipped || bIsPreviewInstance || !OwningCharacter)
	{
		return;
	}

	FVector ViewLoc;
	FRotator ViewRot;

	ViewLoc = OwningCharacter->GetFirstPersonCameraComponent()->GetComponentLocation();
	ViewRot = OwningCharacter->GetFirstPersonCameraComponent()->GetComponentRotation();

	HandleServerStopFire();

	StopActiveSound();
	UnbindInput();

	DetachFromCharacterComponents(OwningCharacter);

	DropWeaponPhysically(ViewLoc, ViewRot);

	constexpr float PickupReactivateDelay = 0.5f;
	GetWorldTimerManager().SetTimer(
		PickupReactivateHandle,
		[this]()
		{
			EnablePickupComponent(true);
		},
		PickupReactivateDelay,
		false);

	bIsEquipped = false;
	OnRep_IsEquipped();

	bIsActiveWeapon = false;
	OnRep_IsActiveWeapon();

	OwningCharacter = nullptr;
	OnRep_OwningCharacter(nullptr);

	CachedInputComponent = nullptr;

	ScheduleAutoDestroy();
}

void AFPSDemoWeaponActor::HandleServerStartFire()
{
	if (!CanServerFire())
	{
		if (CurrentAmmo <= 0)
		{
			if (CanServerReload())
			{
				HandleServerReloadRequest();
			}
			else if (!HasAnyAmmo())
			{
				NotifyOwnerOutOfAmmo();
				HandleServerStopFire();
			}
		}
		return;
	}

	// 自动射击已经在跑，不用再开第一枪
	if (GetWorldTimerManager().IsTimerActive(ServerAutoFireTimerHandle))
	{
		return;
	}

	PerformServerFire();

	if (FireMode == EWeaponFireMode::FullAuto)
	{
		GetWorldTimerManager().SetTimer(
			ServerAutoFireTimerHandle,
			this,
			&AFPSDemoWeaponActor::HandleServerAutoFire,
			FireInterval,
			true,
			FireInterval);
	}
}

void AFPSDemoWeaponActor::HandleServerStopFire()
{
	if (GetWorldTimerManager().IsTimerActive(ServerAutoFireTimerHandle))
	{
		GetWorldTimerManager().ClearTimer(ServerAutoFireTimerHandle);
	}
}

void AFPSDemoWeaponActor::HandleServerAutoFire()
{
	if (!CanServerFire())
	{
		if (CurrentAmmo <= 0)
		{
			if (CanServerReload())
			{
				HandleServerReloadRequest();
			}
			else if (!HasAnyAmmo())
			{
				NotifyOwnerOutOfAmmo();
				HandleServerStopFire();
			}
		}
		return;
	}

	PerformServerFire();
}

void AFPSDemoWeaponActor::PerformServerFire()
{
	if (!HasAuthority() || !OwningCharacter)
	{
		return;
	}

	LastServerFireTime = GetWorld()->GetTimeSeconds();

	CurrentAmmo = FMath::Clamp(CurrentAmmo - 1, 0, MaxAmmo);

	BroadcastAmmoChanged();

	ForceNetUpdate();

	FHitResult Hit;
	FVector ShotDirection = FVector::ForwardVector;
	const bool bHit = PerformServerLineTrace(Hit, ShotDirection);

	if (bHit)
	{
		ApplyServerDamage(Hit, ShotDirection);
	}

	const bool bWasAiming = OwningCharacter->Aiming && OwningCharacter->CanAim;

	const FVector ImpactPoint =
		bHit
		? Hit.ImpactPoint
		: (AimSocketComponent
			? AimSocketComponent->GetComponentLocation() + ShotDirection * 5000.f
			: OwningCharacter->GetActorLocation() + ShotDirection * 5000.f);

	OwningCharacter->CanSprint = false;

	MulticastPlayFireEffects(bWasAiming, ImpactPoint, bHit);
}

bool AFPSDemoWeaponActor::PerformServerLineTrace(FHitResult& OutHit, FVector& OutShotDirection) const
{
	if (!HasAuthority() || !OwningCharacter)
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FVector Start = FVector::ZeroVector;
	FRotator ViewRot = FRotator::ZeroRotator;

	AController* OwnerController = OwningCharacter->GetController();

	if (OwnerController)
	{
		OwnerController->GetPlayerViewPoint(Start, ViewRot);
	}

	if (Start.IsNearlyZero())
	{
		if (UCameraComponent* Camera = OwningCharacter->GetFirstPersonCameraComponent())
		{
			Start = Camera->GetComponentLocation();
			ViewRot = Camera->GetComponentRotation();
		}
		else
		{
			OwningCharacter->GetActorEyesViewPoint(Start, ViewRot);
		}
	}

	const FVector Forward = ViewRot.Vector().GetSafeNormal();
	OutShotDirection = Forward;

	const FVector End = Start + Forward * 10000.f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(WeaponTrace), true);
	Params.bTraceComplex = true;
	Params.bReturnPhysicalMaterial = true;
	Params.AddIgnoredActor(OwningCharacter);
	Params.AddIgnoredActor(this);

	return World->LineTraceSingleByChannel(
		OutHit,
		Start,
		End,
		ECC_GameTraceChannel1,
		Params
	);
}

void AFPSDemoWeaponActor::ApplyServerDamage(const FHitResult& Hit, const FVector& ShotDirection)
{
	if (!HasAuthority() || !OwningCharacter)
	{
		return;
	}

	AActor* HitActor = Hit.GetActor();
	if (!HitActor || HitActor == OwningCharacter)
	{
		return;
	}

	if (AFPSDemoCharacter* HitCharacter = Cast<AFPSDemoCharacter>(HitActor))
	{
		if (HitCharacter->bIsDead)
		{
			return;
		}
	}

	const float DamageOffset = FMath::FRandRange(-DamageVariance, DamageVariance);
	const float FinalDamage = FMath::Max(BaseDamage + DamageOffset, 0.f);

	const float AppliedDamage = UGameplayStatics::ApplyPointDamage(
		HitActor,
		FinalDamage,
		ShotDirection.GetSafeNormal(),
		Hit,
		OwningCharacter->GetController(),
		this,
		UDamageType::StaticClass()
	);

	constexpr float PhysicsImpulseStrength = 20000.f;

	if (UPrimitiveComponent* HitComp = Hit.GetComponent())
	{
		if (HitComp->IsSimulatingPhysics())
		{
			const FVector ImpulseDir = ShotDirection.GetSafeNormal();
			const FVector Impulse = ImpulseDir * PhysicsImpulseStrength;
			HitComp->AddImpulseAtLocation(Impulse, Hit.ImpactPoint);
		}
	}
}

void AFPSDemoWeaponActor::HandleServerReloadRequest()
{
	if (!CanServerReload())
	{
		return;
	}

	if (!OwningCharacter)
	{
		return;
	}

	OwningCharacter->Reloading = true;
	OwningCharacter->CanAim = false;

	MulticastPlayReloadEffects();

	const float ReloadDuration = GetReloadAnimationDuration();
	GetWorldTimerManager().ClearTimer(ServerReloadTimerHandle);
	GetWorldTimerManager().SetTimer(ServerReloadTimerHandle, this, &AFPSDemoWeaponActor::HandleServerReloadComplete, ReloadDuration, false);
}

void AFPSDemoWeaponActor::HandleServerReloadComplete()
{
	GetWorldTimerManager().ClearTimer(ServerReloadTimerHandle);
	if (!OwningCharacter) return;

	OwningCharacter->Reloading = false;
	OwningCharacter->CanAim = true;
	RefillAmmo();
	MulticastFinishReloadEffects();

	if (!OwningCharacter->IsPlayerControlled())
	{
		OnWeaponReady.Broadcast();
	}
}

float AFPSDemoWeaponActor::GetReloadAnimationDuration() const
{
	if (C_ReloadAnimation)
	{
		return C_ReloadAnimation->GetPlayLength();
	}

	return 2.0f;
}

void AFPSDemoWeaponActor::HandleFireVFX(const FVector& HitPointLocation)
{
	if (!FireVFX)
	{
		static int32 LogCount = 0;
		if (LogCount++ < 5)
			UE_LOG(LogTemp, Error, TEXT("[FireVFX] FireVFX is NULL! Set it in DataTable."));
		return;
	}

	if (!WeaponMesh && !WeaponMeshStatic)
	{
		return;
	}

	if (!OwningCharacter)
	{
		return;
	}

	USceneComponent* AttachComp = nullptr;

	const bool bUseFirstPersonVFX = OwningCharacter->IsPlayerControlled() && OwningCharacter->IsLocallyControlled();

	AttachComp = bUseFirstPersonVFX ? WeaponMesh : WeaponMeshStatic;

	if (!AttachComp)
	{
		return;
	}

	if (!AttachComp->DoesSocketExist(TEXT("SOCKET_EmitPoint")))
	{
		static int32 LogCount2 = 0;
		if (LogCount2++ < 5)
			UE_LOG(LogTemp, Error, TEXT("[FireVFX] SOCKET_EmitPoint missing on %s"), *AttachComp->GetName());
		return;
	}

	const FTransform SocketTransform = AttachComp->GetSocketTransform(TEXT("SOCKET_EmitPoint"), RTS_World);
	const FVector HitPointLocationLocal = HitPointLocation.IsNearlyZero() ? FVector(0, 1, 0) : SocketTransform.InverseTransformPosition(HitPointLocation);
	FVector DirLocal = HitPointLocationLocal.GetSafeNormal();

	FVector StandardDir = FVector(0.f, 1.f, 0.f);

	const float Dot = FVector::DotProduct(DirLocal, StandardDir);
	const float ClampedDot = FMath::Clamp(Dot, -1.f, 1.f);

	const float OffsetAngleDegrees = FMath::RadiansToDegrees(FMath::Acos(ClampedDot));

	if (OffsetAngleDegrees >= 10.f)
	{
		DirLocal = StandardDir;
	}

	UNiagaraComponent* NiagaraComp =
		UNiagaraFunctionLibrary::SpawnSystemAttached(
			FireVFX,
			AttachComp,
			TEXT("SOCKET_EmitPoint"),
			FVector::ZeroVector,
			FRotator::ZeroRotator,
			EAttachLocation::SnapToTargetIncludingScale,
			true
		);

	if (NiagaraComp)
	{
		NiagaraComp->SetVectorParameter(TEXT("User.HitPointLocation"), HitPointLocationLocal);
		NiagaraComp->SetVectorParameter(TEXT("User.Dir"), DirLocal);
	}
}

void AFPSDemoWeaponActor::ServerEquip_Implementation(AFPSDemoCharacter* TargetCharacter)
{
	HandleServerEquip(TargetCharacter);
}

void AFPSDemoWeaponActor::ServerActivateWeapon_Implementation()
{
	HandleServerActivateWeapon();
}

void AFPSDemoWeaponActor::ServerDeactivateWeapon_Implementation()
{
	HandleServerDeactivateWeapon();
}

void AFPSDemoWeaponActor::ServerDropWeapon_Implementation()
{
	HandleServerDropWeapon();
}

void AFPSDemoWeaponActor::ServerStartFire_Implementation()
{
	HandleServerStartFire();
}

void AFPSDemoWeaponActor::ServerStopFire_Implementation()
{
	HandleServerStopFire();
}

void AFPSDemoWeaponActor::ServerReload_Implementation()
{
	HandleServerReloadRequest();
}

void AFPSDemoWeaponActor::MulticastPlayFireEffects_Implementation(
	bool bWasAiming,
	FVector_NetQuantize ImpactPoint,
	bool bHadImpact
)
{
	if (!OwningCharacter)
	{
		return;
	}

	const bool bIsLocalPlayerOwner =
		OwningCharacter->IsLocallyControlled() &&
		OwningCharacter->IsPlayerControlled();

	if (bIsLocalPlayerOwner)
	{
		PlayFPCharacterAndWeaponMontage(
			bWasAiming ? C_FireAimedAnimation : C_FireAnimation,
			W_FireAnimation);
	}

	PlayTPCharacterMontage(TP_FireAnimation);
	PlaySound(FireSound);
	HandleFireVFX(bHadImpact ? FVector(ImpactPoint) : FVector::ZeroVector);

	if (!bIsLocalPlayerOwner)
	{
		HandleFireFinished();
	}
}

void AFPSDemoWeaponActor::MulticastPlayReloadEffects_Implementation()
{
	if (!OwningCharacter)
	{
		return;
	}

	const bool bIsOwner = OwningCharacter->IsLocallyControlled();

	if (bIsOwner)
	{
		PlayFPCharacterAndWeaponMontage(C_ReloadAnimation, W_ReloadAnimation);
	}
	else
	{
		PlayTPCharacterMontage(TP_ReloadAnimation);
	}

	if (CurrentAmmo <= 0 && ReloadEmptySound)
	{
		UGameplayStatics::PlaySoundAtLocation(
			this,
			ReloadEmptySound,
			OwningCharacter->GetActorLocation());
	}
	else if (ReloadSound)
	{
		UGameplayStatics::PlaySoundAtLocation(
			this,
			ReloadSound,
			OwningCharacter->GetActorLocation());
	}
}

void AFPSDemoWeaponActor::MulticastFinishReloadEffects_Implementation()
{
	HandleReloadFinished();
}

void AFPSDemoWeaponActor::AttachToOwningCharacterComponents()
{
	if (!OwningCharacter)
	{
		return;
	}

	if (WeaponMeshStatic)
	{
		WeaponMeshStatic->SetSimulatePhysics(false);
		WeaponMeshStatic->SetCollisionProfileName(TEXT("NoCollision"));
	}

	USkeletalMeshComponent* Mesh = OwningCharacter->GetMesh();
	USkeletalMeshComponent* Mesh1P = OwningCharacter->GetMesh1P();

	const FAttachmentTransformRules Rules(EAttachmentRule::SnapToTarget, true);

	if (Mesh1P && WeaponMesh)
	{
		WeaponMesh->AttachToComponent(Mesh1P, Rules, AttachSocketName);
	}

	if (Mesh && WeaponMeshStatic)
	{
		WeaponMeshStatic->AttachToComponent(Mesh, Rules, AttachSocketName);
	}
}

void AFPSDemoWeaponActor::DetachFromCharacterComponents(AFPSDemoCharacter* Character)
{
	if (!Character)
	{
		return;
	}

	if (WeaponMesh && WeaponMesh->GetAttachParent() == Character->GetMesh1P())
	{
		WeaponMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}

	if (WeaponMeshStatic && WeaponMeshStatic->GetAttachParent() == Character->GetMesh())
	{
		WeaponMeshStatic->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}
}

void AFPSDemoWeaponActor::ApplyAnimBlueprints() const
{
	if (!OwningCharacter)
	{
		return;
	}

	if (USkeletalMeshComponent* Mesh1P = OwningCharacter->GetMesh1P())
	{
		if (FPCharacterAnimBlueprintClass)
		{
			UE_LOG(LogTemp, Verbose, TEXT("[ABP] %s -> Mesh1P, Owner=%s, ABP=%s"),
				*GetName(), *OwningCharacter->GetName(), *FPCharacterAnimBlueprintClass->GetName());
			Mesh1P->SetAnimInstanceClass(FPCharacterAnimBlueprintClass);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[ABP] %s: FPCharacterAnimBlueprintClass is null, falling back to default ABP. Owner=%s"),
				*GetName(), *OwningCharacter->GetName());
			OwningCharacter->ResetFirstPersonAnimBP();
		}
	}

	if (USkeletalMeshComponent* Mesh = OwningCharacter->GetMesh())
	{
		if (TPCharacterAnimBlueprintClass)
		{
			Mesh->SetAnimInstanceClass(TPCharacterAnimBlueprintClass);
		}
	}
}

void AFPSDemoWeaponActor::ShowWeaponMeshes(bool bShow)
{
	if (WeaponMesh || WeaponMeshStatic)
	{
		WeaponMesh->SetVisibility(bShow);
		WeaponMeshStatic->SetVisibility(bShow);
	}

	if (WeaponMesh || WeaponMeshStatic)
	{
		SetStaticMeshComponentsVisibility(bShow);
	}
}

void AFPSDemoWeaponActor::HandleActivateWeaponVisuals(bool bFromReplication)
{
	bFireInputHeld = false;
	SetWeaponActionsLocked(false);
	ShowWeaponMeshes(true);
	TryBindInput();

	Unholster();
}

void AFPSDemoWeaponActor::HandleDeactivateWeaponVisuals(bool bFromReplication)
{
	SetWeaponActionsLocked(true);
	if (GetWorldTimerManager().IsTimerActive(ClientAutoFireTimerHandle))
		GetWorldTimerManager().ClearTimer(ClientAutoFireTimerHandle);
	bFireInputHeld = false;

	if (!bIsEquipped || !OwningCharacter)
	{
		ShowWeaponMeshes(true);
	}
	else {
		ShowWeaponMeshes(false);
	}

	UnbindInput();

	if (bIsPreviewInstance || !OwningCharacter)
	{
		return;
	}

	if (OwningCharacter->Reloading)
	{
		OwningCharacter->Reloading = false;
		OwningCharacter->CanAim = false;
		OwningCharacter->Aiming = false;
	}
}

void AFPSDemoWeaponActor::ApplyDroppedPhysicsState()
{
	if (!WeaponMeshStatic)
	{
		return;
	}

	WeaponMeshStatic->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	WeaponMeshStatic->SetCollisionObjectType(ECC_WorldDynamic);
	WeaponMeshStatic->SetCollisionResponseToAllChannels(ECR_Block);
	WeaponMeshStatic->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	if (HasAuthority())
	{
		WeaponMeshStatic->SetSimulatePhysics(true);
	}
	else
	{
		WeaponMeshStatic->SetSimulatePhysics(false);
	}
}

void AFPSDemoWeaponActor::DropWeaponPhysically(const FVector& ViewLoc, const FRotator& ViewRot) {
	ApplyDroppedPhysicsState();

	const FVector Forward = ViewRot.Vector();
	const FVector Up = FVector::UpVector;

	const FVector DropOrigin = ViewLoc + Forward * 60.f + FVector::UpVector * 20.f;
	SetActorLocation(DropOrigin, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(ViewRot);

	const FVector DropImpulse =
		Forward * 400.f +
		Up * 200.f;

	if (WeaponMeshStatic->IsSimulatingPhysics())
	{
		WeaponMeshStatic->SetPhysicsLinearVelocity(FVector::ZeroVector);
		WeaponMeshStatic->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);

		WeaponMeshStatic->AddImpulse(DropImpulse, NAME_None, true);

		const FVector RandomSpin(
			FMath::FRandRange(-200.f, 200.f),
			FMath::FRandRange(-200.f, 200.f),
			FMath::FRandRange(-200.f, 200.f));

		WeaponMeshStatic->AddAngularImpulseInDegrees(RandomSpin, NAME_None, true);
	}
}

void AFPSDemoWeaponActor::OnRep_OwningCharacter(AFPSDemoCharacter* PreviousOwner)
{
	if (PreviousOwner && PreviousOwner != OwningCharacter)
	{
		DetachFromCharacterComponents(PreviousOwner);
	}

	if (OwningCharacter)
	{
		AttachToOwningCharacterComponents();
		SetOwner(OwningCharacter);
		TryBindInput();
	}
	else
	{
		SetOwner(nullptr);
	}
}

void AFPSDemoWeaponActor::OnRep_IsEquipped()
{
	if (bIsEquipped)
	{
		HandlePickupComponentPostEquip();
		AttachToOwningCharacterComponents();
		if (HasAuthority()) {
			CancelAutoDestroy();
		}
	}
	else
	{
		DetachFromCharacterComponents(OwningCharacter);
		ApplyDroppedPhysicsState();
		ShowWeaponMeshes(true);
		if (HasAuthority())
		{
			ScheduleAutoDestroy();
		}
	}
}

void AFPSDemoWeaponActor::OnRep_IsActiveWeapon()
{
	UE_LOG(LogTemp, Warning, TEXT("[ABP] OnRep_IsActiveWeapon: %s bIsActiveWeapon=%d, HasAuthority=%d"),
		*GetName(), bIsActiveWeapon, HasAuthority());

	if (bIsActiveWeapon)
	{
		ApplyAnimBlueprints();
		HandleActivateWeaponVisuals(true);
	}
	else
	{
		HandleDeactivateWeaponVisuals(true);
	}
}

void AFPSDemoWeaponActor::ClientPlayFireEffects()
{
	if (!bIsActiveWeapon || !OwningCharacter || !OwningCharacter->IsLocallyControlled())
		return;
	if (!bFireInputHeld || bWeaponActionsLocked || CurrentAmmo <= 0)
	{
		GetWorldTimerManager().ClearTimer(ClientAutoFireTimerHandle);
		return;
	}

	const bool bWasAiming = OwningCharacter->Aiming && OwningCharacter->CanAim;
	UAnimMontage* CharMontage = bWasAiming ? C_FireAimedAnimation : C_FireAnimation;
	UAnimInstance* CharAnim = OwningCharacter->GetMesh1P() ?
		OwningCharacter->GetMesh1P()->GetAnimInstance() : nullptr;

	if (CharAnim && CharMontage)
	{
		if (FireMode == EWeaponFireMode::SemiAuto || !CharAnim->Montage_IsPlaying(CharMontage))
		{
			CharAnim->Montage_Play(CharMontage, 1.f);
		}
	}

	if (WeaponMesh && W_FireAnimation)
	{
		UAnimInstance* WeaponAnim = WeaponMesh->GetAnimInstance();
		if (WeaponAnim)
		{
			if (FireMode == EWeaponFireMode::SemiAuto || !WeaponAnim->Montage_IsPlaying(W_FireAnimation))
			{
				WeaponAnim->Montage_Play(W_FireAnimation, 1.f);
			}
		}
	}

	HandleFireVFX(FVector::ZeroVector);

	if (FireSound && OwningCharacter)
	{
		UGameplayStatics::PlaySoundAtLocation(
			this,
			FireSound,
			OwningCharacter->GetActorLocation()
		);
	}
}

void AFPSDemoWeaponActor::TryBindInput()
{
	if (CachedInputComponent) { return; }
	if (bIsPreviewInstance) { return; }
	if (!bIsActiveWeapon) { return; }
	if (!OwningCharacter) { return; }
	if (!OwningCharacter->IsLocallyControlled()) { return; }

	BindInput();
}

void AFPSDemoWeaponActor::NotifyWeaponReady()
{
	if (HasAuthority())
	{
		GetWorldTimerManager().ClearTimer(WeaponReadyDelayTimerHandle);
	}

	OnWeaponReady.Broadcast();
}

void AFPSDemoWeaponActor::NotifyOwnerOutOfAmmo()
{
	if (!HasAuthority() || !OwningCharacter)
	{
		return;
	}

	OwningCharacter->HandleActiveWeaponOutOfAmmo(this);
}

void AFPSDemoWeaponActor::ScheduleAutoDestroy()
{
	if (!HasAuthority() || bIsEquipped)
	{
		return;
	}

	if (UnpickedLifeSpan <= 0.f)
	{
		Destroy();
		return;
	}

	GetWorldTimerManager().ClearTimer(AutoDestroyTimerHandle);
	GetWorldTimerManager().SetTimer(
		AutoDestroyTimerHandle,
		this,
		&AFPSDemoWeaponActor::HandleAutoDestroyTimerExpired,
		UnpickedLifeSpan,
		false);
}

void AFPSDemoWeaponActor::CancelAutoDestroy()
{
	if (!HasAuthority())
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(AutoDestroyTimerHandle);
}

void AFPSDemoWeaponActor::HandleAutoDestroyTimerExpired()
{
	if (!HasAuthority())
	{
		return;
	}

	if (!bIsEquipped)
	{
		Destroy();
	}
}

void AFPSDemoWeaponActor::ApplyWeaponData()
{
	if (!WeaponDataTable || WeaponDataRowName.IsNone())
	{
		return;
	}

	const FWeaponDataRow* Row = WeaponDataTable->FindRow<FWeaponDataRow>(
		WeaponDataRowName, TEXT("ApplyWeaponData"));

	if (!Row)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WeaponActor] Row not found: %s"), *WeaponDataRowName.ToString());
		return;
	}

	TargetSlot = Row->TargetSlot;
	FireMode = Row->FireMode;
	MaxAmmo = Row->MaxAmmo;
	DefaultMagazineNum = Row->DefaultMagazineNum;
	BaseDamage = Row->BaseDamage;
	DamageVariance = Row->DamageVariance;
	FireInterval = Row->FireInterval;
	UnpickedLifeSpan = Row->UnpickedLifeSpan;

	if (!Row->FireSound.IsNull())      FireSound = Row->FireSound.LoadSynchronous();
	if (!Row->ReloadSound.IsNull())    ReloadSound = Row->ReloadSound.LoadSynchronous();
	if (!Row->ReloadEmptySound.IsNull()) ReloadEmptySound = Row->ReloadEmptySound.LoadSynchronous();
	if (!Row->UnholsterSound.IsNull()) UnholsterSound = Row->UnholsterSound.LoadSynchronous();

	if (!Row->C_FireAnimation.IsNull())      C_FireAnimation = Row->C_FireAnimation.LoadSynchronous();
	if (!Row->C_FireAimedAnimation.IsNull()) C_FireAimedAnimation = Row->C_FireAimedAnimation.LoadSynchronous();
	if (!Row->C_ReloadAnimation.IsNull())    C_ReloadAnimation = Row->C_ReloadAnimation.LoadSynchronous();
	if (!Row->C_UnholsterAnimation.IsNull()) C_UnholsterAnimation = Row->C_UnholsterAnimation.LoadSynchronous();
	if (!Row->W_FireAnimation.IsNull())      W_FireAnimation = Row->W_FireAnimation.LoadSynchronous();
	if (!Row->W_ReloadAnimation.IsNull())    W_ReloadAnimation = Row->W_ReloadAnimation.LoadSynchronous();
	if (!Row->W_UnholsterAnimation.IsNull()) W_UnholsterAnimation = Row->W_UnholsterAnimation.LoadSynchronous();
	if (!Row->TP_FireAnimation.IsNull())     TP_FireAnimation = Row->TP_FireAnimation.LoadSynchronous();
	if (!Row->TP_ReloadAnimation.IsNull())   TP_ReloadAnimation = Row->TP_ReloadAnimation.LoadSynchronous();

	if (!Row->FireVFX.IsNull())        FireVFX = Row->FireVFX.LoadSynchronous();

	if (!Row->FPCharacterAnimBlueprintClass.IsNull())
		FPCharacterAnimBlueprintClass = Row->FPCharacterAnimBlueprintClass.LoadSynchronous();
	if (!Row->TPCharacterAnimBlueprintClass.IsNull())
		TPCharacterAnimBlueprintClass = Row->TPCharacterAnimBlueprintClass.LoadSynchronous();
}

void AFPSDemoWeaponActor::OnRep_AmmoChanged()
{
	BroadcastAmmoChanged();
}

void AFPSDemoWeaponActor::BroadcastAmmoChanged()
{
	OnAmmoChanged.Broadcast(CurrentAmmo, TotalAmmo);
}
