#include "FPSDemoAICharacter.h"
#include "FPSDemoWeaponActor.h"
#include "FPSDemoGameState.h"

#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISenseConfig_Damage.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISense_Damage.h"

#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

AFPSDemoAICharacter::AFPSDemoAICharacter()
{
	AutoPossessAI = EAutoPossessAI::PlacedInWorld;

	if (Mesh1P)
	{
		Mesh1P->DestroyComponent();
		Mesh1P = nullptr;
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bUseControllerDesiredRotation = true;
		MoveComp->bOrientRotationToMovement = false;
	}

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = true;

	PerceptionComponent = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("PerceptionComponent"));

	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	if (SightConfig)
	{
		SightConfig->SightRadius = 3000.f;
		SightConfig->LoseSightRadius = 3500.f;
		SightConfig->PeripheralVisionAngleDegrees = 70.f;
		SightConfig->SetMaxAge(2.f);
		SightConfig->DetectionByAffiliation.bDetectEnemies = true;
		SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
		SightConfig->DetectionByAffiliation.bDetectNeutrals = true;

		if (PerceptionComponent)
		{
			PerceptionComponent->ConfigureSense(*SightConfig);
			PerceptionComponent->SetDominantSense(SightConfig->GetSenseImplementation());
		}
	}

	DamageConfig = CreateDefaultSubobject<UAISenseConfig_Damage>(TEXT("DamageConfig"));
	if (DamageConfig && PerceptionComponent)
	{
		DamageConfig->SetMaxAge(5.f);
		PerceptionComponent->ConfigureSense(*DamageConfig);
	}

	if (PerceptionComponent)
	{
		PerceptionComponent->OnPerceptionUpdated.AddDynamic(this, &AFPSDemoAICharacter::HandlePerceptionUpdated);
	}
}


void AFPSDemoAICharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AFPSDemoAICharacter, CurrentTargetActor);
	DOREPLIFETIME(AFPSDemoAICharacter, bHasDetectedPlayer);
}

void AFPSDemoAICharacter::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		TryEquipDefaults();
	}
}

void AFPSDemoAICharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	HandleControllerReady();
}

void AFPSDemoAICharacter::OnRep_Controller()
{
	Super::OnRep_Controller();
	HandleControllerReady();
}

void AFPSDemoAICharacter::HandleControllerReady()
{
	if (HasAuthority())
	{
		TryEquipDefaults();
	}
}

void AFPSDemoAICharacter::TryEquipDefaults()
{
	if (HasAuthority() && CurrentWeaponActor)
	{
		CurrentWeaponActor->ActivateWeapon();
		BindWeaponReadyDelegate();
	}
}

void AFPSDemoAICharacter::StartFire()
{
	if (!HasAuthority() || IsMatchEnded()) return;

	bWantsToFire = true;

	if (CurrentWeaponActor && !CurrentWeaponActor->AreWeaponActionsLocked())
	{
		CurrentWeaponActor->Fire();
	}
}

void AFPSDemoAICharacter::StopFire()
{
	if (!HasAuthority()) return;

	bWantsToFire = false;

	if (CurrentWeaponActor)
	{
		CurrentWeaponActor->StopFire();
	}
}

void AFPSDemoAICharacter::RequestReload()
{
	if (!HasAuthority() || !CurrentWeaponActor || IsMatchEnded()) return;

	CurrentWeaponActor->Reload();
}

bool AFPSDemoAICharacter::IsWeaponBusy() const
{
	if (!CurrentWeaponActor) return true;
	return CurrentWeaponActor->AreWeaponActionsLocked() || Reloading;
}

void AFPSDemoAICharacter::SetTargetActor(AActor* NewTarget)
{
	if (CurrentTargetActor == NewTarget) return;

	// 结算阶段禁止锁定新目标，只允许清除目标
	if (IsMatchEnded() && NewTarget != nullptr) return;

	CurrentTargetActor = NewTarget;

	if (HasAuthority())
	{
		if (!CurrentTargetActor && bWantsToFire)
		{
			StopFire();
		}
	}
}

void AFPSDemoAICharacter::HandlePerceptionUpdated(const TArray<AActor*>& UpdatedActors)
{
	if (!HasAuthority() || !PerceptionComponent || IsMatchEnded()) return;

	TArray<AActor*> SeenActors;
	PerceptionComponent->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(), SeenActors);

	AActor* BestCandidate = ChooseBestTarget(SeenActors);

	if (BestCandidate)
	{
		if (!CurrentTargetActor)
		{
			SetHasDetectedPlayer(true);
			SetTargetActor(BestCandidate);
		}
		else if (IsBetterVisualTarget(BestCandidate, CurrentTargetActor))
		{
			SetTargetActor(BestCandidate);
		}
	}
	else
	{
		SetTargetActor(nullptr);
		SetHasDetectedPlayer(false);
	}
}

float AFPSDemoAICharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);

	if (Applied > 0.f && HasAuthority())
	{
		if (UWorld* World = GetWorld())
		{
			APawn* InstigatorPawn = EventInstigator ? EventInstigator->GetPawn() : nullptr;
			AActor* DamageInstigatorActor = DamageCauser ? DamageCauser : InstigatorPawn;

			const FVector InstigatorLocation = DamageInstigatorActor
				? DamageInstigatorActor->GetActorLocation()
				: GetActorLocation();

			UAISense_Damage::ReportDamageEvent(
				World, this, DamageInstigatorActor,
				Applied, GetActorLocation(), InstigatorLocation);
		}

		SetHasDetectedPlayer(true);

		AActor* TrueAttacker = nullptr;
		if (EventInstigator) TrueAttacker = EventInstigator->GetPawn();
		if (!TrueAttacker && DamageCauser)
		{
			if (APawn* OwnerPawn = Cast<APawn>(DamageCauser->GetOwner()))
				TrueAttacker = OwnerPawn;
			else
				TrueAttacker = DamageCauser;
		}
		if (TrueAttacker) SetTargetActor(TrueAttacker);
	}

	return Applied;
}

AActor* AFPSDemoAICharacter::ChooseBestTarget(const TArray<AActor*>& Candidates) const
{
	AActor* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	const FVector MyLocation = GetActorLocation();

	for (AActor* Candidate : Candidates)
	{
		if (!IsValid(Candidate) || Candidate == this) continue;
		if (const AFPSDemoCharacter* CandidateCharacter = Cast<AFPSDemoCharacter>(Candidate))
		{
			if (CandidateCharacter->bIsDead) continue;
		}

		const float DistSq = FVector::DistSquared(MyLocation, Candidate->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			Best = Candidate;
			BestDistSq = DistSq;
		}
	}
	return Best;
}

void AFPSDemoAICharacter::OnRep_CurrentTargetActor()
{
	if (!HasAuthority() && !CurrentTargetActor && bWantsToFire)
	{
		bWantsToFire = false;
	}
}

void AFPSDemoAICharacter::SetHasDetectedPlayer(bool bNewState)
{
	if (bHasDetectedPlayer == bNewState) return;

	bHasDetectedPlayer = bNewState;
	if (!bHasDetectedPlayer)
	{
		SetTargetActor(nullptr);
		StopFire();
	}
}

bool AFPSDemoAICharacter::IsBetterVisualTarget(AActor* Candidate, AActor* Current) const
{
	if (!IsValid(Candidate)) return false;
	if (!IsValid(Current)) return true;

	const FVector MyLocation = GetActorLocation();
	const float DistToCandidateSq = FVector::DistSquared(MyLocation, Candidate->GetActorLocation());
	const float DistToCurrentSq = FVector::DistSquared(MyLocation, Current->GetActorLocation());

	return DistToCandidateSq + KINDA_SMALL_NUMBER < DistToCurrentSq;
}

void AFPSDemoAICharacter::BindWeaponReadyDelegate()
{
	if (!HasAuthority() || !CurrentWeaponActor) return;

	CurrentWeaponActor->OnWeaponReady.RemoveDynamic(this, &AFPSDemoAICharacter::HandleWeaponReady);
	CurrentWeaponActor->OnWeaponReady.AddDynamic(this, &AFPSDemoAICharacter::HandleWeaponReady);
}

void AFPSDemoAICharacter::HandleWeaponReady()
{
	if (!HasAuthority()) return;

	// OnWeaponReady 只在换弹完成后触发，恢复开火
	if (bWantsToFire && CurrentTargetActor && !Reloading)
	{
		CurrentWeaponActor->Fire();
	}
}

void AFPSDemoAICharacter::HandleActiveWeaponOutOfAmmo(AFPSDemoWeaponActor* DepletedWeapon)
{
	if (!HasAuthority() || !DepletedWeapon || DepletedWeapon != CurrentWeaponActor) return;

	if (CurrentWeaponSlot != EWeaponSlot::Primary) return;

	AFPSDemoWeaponActor* SecondaryWeapon = GetWeaponInSlot(EWeaponSlot::Secondary);
	if (!SecondaryWeapon || !SecondaryWeapon->HasAnyAmmo()) return;

	SetCurrentWeaponSlot(EWeaponSlot::Secondary);
}

void AFPSDemoAICharacter::OnRep_CurrentWeaponSlot(EWeaponSlot PreviousSlot)
{
	Super::OnRep_CurrentWeaponSlot(PreviousSlot);
	BindWeaponReadyDelegate();
}
