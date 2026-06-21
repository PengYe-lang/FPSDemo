#include "FPSDemoPickUpComponent.h"
#include "FPSDemoCharacter.h"
#include "FPSDemoWeaponActor.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"

UFPSDemoPickUpComponent::UFPSDemoPickUpComponent()
{
	SphereRadius = 32.f;

	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);

	SetGenerateOverlapEvents(true);
	SetHiddenInGame(true);
	SetCanEverAffectNavigation(false);

	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UFPSDemoPickUpComponent::BeginPlay()
{
	Super::BeginPlay();

	CacheWeaponFromOwner();

	if (!CachedWeapon)
	{
		UE_LOG(LogTemp, Warning, TEXT("PickUpComponent: No owning weapon found on %s"), *GetNameSafe(GetOwner()));
		SetComponentTickEnabled(false);
		SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return;
	}

	OnComponentBeginOverlap.AddDynamic(this, &UFPSDemoPickUpComponent::OnSphereBeginOverlap);

	PrimaryComponentTick.TickInterval = 0.1f;
}

void UFPSDemoPickUpComponent::OnRegister()
{
	Super::OnRegister();
	CacheWeaponFromOwner();
}

#if WITH_EDITOR
void UFPSDemoPickUpComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	CacheWeaponFromOwner();
}
#endif

void UFPSDemoPickUpComponent::CacheWeaponFromOwner()
{
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		CachedWeapon = nullptr;
		return;
	}

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		CachedWeapon = nullptr;
		return;
	}

	// 如果组件直接挂在武器 Actor 上，Owner 就是武器
	if (AFPSDemoWeaponActor* Weapon = Cast<AFPSDemoWeaponActor>(OwnerActor))
	{
		CachedWeapon = Weapon;
		return;
	}

	// 若组件在武器的子组件上，可以继续向上追溯
	if (USceneComponent* ParentComp = GetAttachParent())
	{
		if (AFPSDemoWeaponActor* WeaponFromAttach = Cast<AFPSDemoWeaponActor>(ParentComp->GetOwner()))
		{
			CachedWeapon = WeaponFromAttach;
			return;
		}
	}

	CachedWeapon = nullptr;
}

void UFPSDemoPickUpComponent::OnSphereBeginOverlap(UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	AFPSDemoCharacter* Character = Cast<AFPSDemoCharacter>(OtherActor);

	TryPickup(Character);
}

void UFPSDemoPickUpComponent::OnSphereEndOverlap(UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	AFPSDemoCharacter* Character = Cast<AFPSDemoCharacter>(OtherActor);

	if (Character && IsComponentTickEnabled()) {
		SetComponentTickEnabled(false);
	}
}

void UFPSDemoPickUpComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	ProcessCurrentOverlaps();
}

void UFPSDemoPickUpComponent::TryPickup(AFPSDemoCharacter* Character)
{
	if (!Character || !CachedWeapon)
	{
		return;
	}

	// 多人游戏：拾取和装备必须只在服务器执行。
	if (!Character->HasAuthority())
	{
		return;
	}

	if (!Character->CanEquipWeaponInSlot(CachedWeapon->GetTargetSlot(), CachedWeapon))
	{
		SetComponentTickEnabled(true);
		return;
	}

	if (Character->EquipWeaponActor(CachedWeapon))
	{
		SetComponentTickEnabled(false);
		OnPickUp.Broadcast(Character);
	}
}

void UFPSDemoPickUpComponent::ProcessCurrentOverlaps()
{
	if (!CachedWeapon)
	{
		return;
	}

	TArray<AActor*> OverlappingActors;
	GetOverlappingActors(OverlappingActors, AFPSDemoCharacter::StaticClass());

	for (AActor* Actor : OverlappingActors)
	{
		if (AFPSDemoCharacter* Character = Cast<AFPSDemoCharacter>(Actor))
		{
			TryPickup(Character);
		}
	}
}
