#include "FPSDemoPlayerController.h"
#include "FPSDemoGameInstance.h"
#include "FPSDemoGameState.h"
#include "GameFramework/PlayerState.h"

void AFPSDemoPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		if (const UFPSDemoGameInstance* GI = GetGameInstance<UFPSDemoGameInstance>())
		{
			const FString DesiredName = GI->GetDesiredPlayerName();
			if (!DesiredName.IsEmpty())
			{
				ServerRequestSetPlayerName(DesiredName);
			}
		}
	}
}

void AFPSDemoPlayerController::ServerRequestSetPlayerName_Implementation(const FString& InPlayerName)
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