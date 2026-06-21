#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "FPSDemoGameState.h"
#include "FPSDemoAIController.h"
#include "FPSDemoGameMode.generated.h"

class AFPSDemoPlayerState;
class AFPSDemoGameState;
class AFPSDemoCharacter;

UCLASS(MinimalAPI)
class AFPSDemoGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AFPSDemoGameMode();

	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

	void NotifyPlayerKilled(AFPSDemoCharacter* Victim, AController* KillerController, bool bIsHeadShot);

protected:
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	UPROPERTY(EditDefaultsOnly, Category = "Maps")
	FName MainMenuMapName = TEXT("Tittle");

	/** 热身/比赛/结算阶段时长（秒） */
	UPROPERTY(EditDefaultsOnly, Category = "Match")
	float WarmupDuration;

	UPROPERTY(EditDefaultsOnly, Category = "Match")
	float MatchDuration;

	UPROPERTY(EditDefaultsOnly, Category = "Match")
	float PostMatchDuration;

	UPROPERTY(EditDefaultsOnly, Category = "Match")
	int32 DesiredPlayerCount = 8;

	UPROPERTY(EditDefaultsOnly, Category = "AI")
	TArray<FString> AIPresetNames;

	UPROPERTY(EditDefaultsOnly, Category = "AI")
	TSubclassOf<AFPSDemoAIController> BotControllerClass;

private:
	void EnterMatchPhase(EMatchPhase NewPhase);
	void AdvanceToNextPhase();
	void HandlePhaseEnded(EMatchPhase FinishedPhase);
	void SpawnOneAIForWarmup();
	void HandleMatchStart();
	void HandleMatchEnd();

	UPROPERTY()
	TSet<FString> UsedAINames;

	FString AcquireUniqueAIName();

	AActor* ChooseRandomPlayerStart(AController* Player) const;

	EMatchPhase CurrentPhase;
	float CurrentPhaseTimeRemaining;
};