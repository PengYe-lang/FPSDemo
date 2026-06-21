#pragma once
#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "NiagaraSystem.h"
#include "FPSDemoWeaponEnums.h"
#include "FPSDemoWeaponData.generated.h"

USTRUCT(BlueprintType)
struct FWeaponDataRow : public FTableRowBase
{
    GENERATED_BODY()

    // ����
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Basic")
    FText DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Basic")
    EWeaponTargetSlot TargetSlot = EWeaponTargetSlot::Primary;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Basic")
    EWeaponFireMode FireMode = EWeaponFireMode::SemiAuto;

    // ��ҩ
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo")
    int32 MaxAmmo = 30;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo")
    int32 DefaultMagazineNum = 3;

    // �˺�
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
    float BaseDamage = 20.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
    float DamageVariance = 5.f;

    // ����
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gameplay")
    float FireInterval = 0.1f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gameplay")
    float UnpickedLifeSpan = 10.f;

    // ��Ч
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
    TSoftObjectPtr<USoundBase> FireSound;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
    TSoftObjectPtr<USoundBase> ReloadSound;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
    TSoftObjectPtr<USoundBase> ReloadEmptySound;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Audio")
    TSoftObjectPtr<USoundBase> UnholsterSound;

    // ����
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftObjectPtr<UAnimMontage> C_FireAnimation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftObjectPtr<UAnimMontage> C_FireAimedAnimation;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftObjectPtr<UAnimMontage> C_ReloadAnimation;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftObjectPtr<UAnimMontage> C_UnholsterAnimation;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftObjectPtr<UAnimMontage> W_FireAnimation;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftObjectPtr<UAnimMontage> W_ReloadAnimation;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftObjectPtr<UAnimMontage> W_UnholsterAnimation;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftObjectPtr<UAnimMontage> TP_FireAnimation;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftObjectPtr<UAnimMontage> TP_ReloadAnimation;

    // VFX
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VFX")
    TSoftObjectPtr<UNiagaraSystem> FireVFX;

    // ABP
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftClassPtr<UAnimInstance> FPCharacterAnimBlueprintClass;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
    TSoftClassPtr<UAnimInstance> TPCharacterAnimBlueprintClass;
};