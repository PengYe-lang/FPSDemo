#include "FPSDemoPlayerState.h"
#include "Net/UnrealNetwork.h"

AFPSDemoPlayerState::AFPSDemoPlayerState()
{
	Kills = 0;
	Kills_HeadShot = 0;
	Deaths = 0;
	SetScore(0.f);
	HeadShotRate = 0.f;
}

void AFPSDemoPlayerState::AddKill(bool bIsHeadShot)
{
	if (HasAuthority())
	{
		++Kills;
		if (bIsHeadShot) {
			++Kills_HeadShot;
		}
		if (Kills == 0) {
			HeadShotRate = 0;
		}
		else {
			HeadShotRate = static_cast<float>(Kills_HeadShot) / Kills;
		}
		float ScoreDelta = bIsHeadShot ? 2.f : 1.f;
		SetScore(GetScore() + ScoreDelta);
		BroadcastStatsChanged();
	}
}

void AFPSDemoPlayerState::AddDeath()
{
	if (HasAuthority())
	{
		++Deaths;
		BroadcastStatsChanged();
	}
}

void AFPSDemoPlayerState::ResetStats()
{
	if (!HasAuthority())
	{
		return;
	}

	Kills = 0;
	Kills_HeadShot = 0;
	Deaths = 0;
	HeadShotRate = 0.f;
	SetScore(0.f);

	BroadcastStatsChanged();
}

void AFPSDemoPlayerState::OnRep_Stats()
{
	BroadcastStatsChanged();
}

void AFPSDemoPlayerState::BroadcastStatsChanged()
{
	OnScoreChanged.Broadcast();
}

void AFPSDemoPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AFPSDemoPlayerState, Kills);
	DOREPLIFETIME(AFPSDemoPlayerState, Kills_HeadShot);
	DOREPLIFETIME(AFPSDemoPlayerState, Deaths);
	DOREPLIFETIME(AFPSDemoPlayerState, HeadShotRate);
}