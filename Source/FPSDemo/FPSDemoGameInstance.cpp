#include "FPSDemoGameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

void UFPSDemoGameInstance::Init()
{
	Super::Init();

	if (DesiredPlayerName.IsEmpty())
	{
		DesiredPlayerName = FPlatformProcess::ComputerName(); // 默认值
	}
}

void UFPSDemoGameInstance::SetDesiredPlayerName(const FString& NewName)
{
	if (!NewName.IsEmpty())
	{
		DesiredPlayerName = NewName;
	}
}

void UFPSDemoGameInstance::HostLANGame(const FString& MapName)
{
	if (UWorld* World = GetWorld())
	{
		const FString Options = TEXT("listen");
		UGameplayStatics::OpenLevel(World, FName(*MapName), true, Options);
	}

	LastHostIPAddress = QueryLocalIPAddress();
}

void UFPSDemoGameInstance::JoinLANGame(const FString& Address)
{
	ClientSetHostIPAddress(Address);

	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			// 确保地址包含端口号（默认 7777）
			FString FullAddress = Address;
			if (!FullAddress.Contains(TEXT(":")))
			{
				FullAddress += TEXT(":7777");
			}
			PC->ClientTravel(FullAddress, ETravelType::TRAVEL_Absolute);
		}
	}
}

FString UFPSDemoGameInstance::QueryLocalIPAddress() const
{
	ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SocketSubsystem)
	{
		return TEXT("0.0.0.0");
	}

	bool bCanBind = false;
	TSharedRef<FInternetAddr> LocalAddr = SocketSubsystem->GetLocalHostAddr(*GLog, bCanBind);

	if (LocalAddr->IsValid())
	{
		return LocalAddr->ToString(false);
	}

	return TEXT("0.0.0.0");
}

void UFPSDemoGameInstance::ClientSetHostIPAddress(const FString& Address)
{
	LastHostIPAddress = Address;
}