#pragma once
#include "CoreMinimal.h"
#include "FPSDemoWeaponEnums.generated.h"

UENUM(BlueprintType)
enum class EWeaponFireMode : uint8
{
    SemiAuto  UMETA(DisplayName = "Semi Auto"),
    FullAuto  UMETA(DisplayName = "Full Auto")
};

UENUM(BlueprintType)
enum class EWeaponTargetSlot : uint8
{
    Primary   UMETA(DisplayName = "Primary"),
    Secondary UMETA(DisplayName = "Secondary")
};