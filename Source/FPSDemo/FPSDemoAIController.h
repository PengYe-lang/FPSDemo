// FPSDemoAIController.h

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "FPSDemoAIController.generated.h"

/**
 * 基于插值的 AI 控制器，让 SetFocus 旋转更平滑
 */
UCLASS(MinimalAPI)
class AFPSDemoAIController : public AAIController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;

	AFPSDemoAIController();
	UPROPERTY(EditAnywhere, Category = "Spawn")
	TSubclassOf<APawn> DesiredPawnClass;

	UFUNCTION(Server, Reliable)
	void ServerRequestSetPlayerName(const FString& InPlayerName);

	/** 结算时禁用 AI：停止行为树、移动、清除目标 */
	void DisableAI();

protected:
	/** 控制器旋转插值速度（越小越慢） */
	UPROPERTY(EditAnywhere, Category = "Aiming")
	float ControlRotationInterpSpeed;

	/** 是否在没有 Focus 时也平滑对准 */
	UPROPERTY(EditAnywhere, Category = "Aiming")
	bool bSmoothWhenNoFocus;

	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn) override;
};