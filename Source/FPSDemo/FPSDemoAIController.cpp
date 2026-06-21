// FPSDemoAIController.cpp

#include "FPSDemoAIController.h"
#include "FPSDemoAICharacter.h"
#include "FPSDemoGameState.h"
#include "BrainComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"

AFPSDemoAIController::AFPSDemoAIController()
{
	bWantsPlayerState = true;
	ControlRotationInterpSpeed = 6.f;
	bSmoothWhenNoFocus = false;
}

void AFPSDemoAIController::BeginPlay()
{
	Super::BeginPlay();
}

void AFPSDemoAIController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	APawn* MyPawn = GetPawn();
	if (!MyPawn)
	{
		return;
	}
	const AActor* FocusActor = GetFocusActor();
	const FVector FocusLocation = GetFocalPoint();

	if (!FocusActor && FocusLocation.IsNearlyZero() && !bSmoothWhenNoFocus)
	{
		return;
	}

	const FVector PawnLocation = MyPawn->GetActorLocation();
	FVector LookAtLocation = FocusLocation;

	if (FocusActor)
	{
		LookAtLocation = FocusActor->GetActorLocation();
	}

	if (LookAtLocation.IsNearlyZero())
	{
		return;
	}

	const FRotator DesiredRotation = (LookAtLocation - PawnLocation).Rotation();
	const FRotator CurrentRotation = GetControlRotation();

	const FRotator SmoothedRotation = FMath::RInterpTo(
		CurrentRotation,
		DesiredRotation,
		DeltaTime,
		ControlRotationInterpSpeed
	);

	SetControlRotation(SmoothedRotation);

	if (bUpdatePawn)
	{
		MyPawn->FaceRotation(SmoothedRotation, DeltaTime);
	}
}

void AFPSDemoAIController::DisableAI()
{
	// 停止行为树
	if (BrainComponent)
	{
		BrainComponent->StopLogic(TEXT("MatchEnded"));
	}

	// 停止移动
	StopMovement();

	// 清除聚焦目标
	ClearFocus(EAIFocusPriority::Gameplay);

	// 通知 AI 角色停火
	if (AFPSDemoAICharacter* AIChar = Cast<AFPSDemoAICharacter>(GetPawn()))
	{
		AIChar->StopFire();
		AIChar->SetTargetActor(nullptr);
	}
}

void AFPSDemoAIController::ServerRequestSetPlayerName_Implementation(const FString& InPlayerName)
{
	if (PlayerState && !InPlayerName.IsEmpty())
	{
		PlayerState->SetPlayerName(InPlayerName);
	}

	if (AFPSDemoGameState* GS = GetWorld() ? GetWorld()->GetGameState<AFPSDemoGameState>() : nullptr)
	{
		GS->RefreshScoreboard();
	}
}