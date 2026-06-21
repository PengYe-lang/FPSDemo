#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "FPSDemoPlayerController.generated.h"

UCLASS(MinimalAPI)
class AFPSDemoPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;

protected:
	UFUNCTION(Server, Reliable)
	void ServerRequestSetPlayerName(const FString& InPlayerName);
};