#include "FPSDemoGameState.h"
#include "Net/UnrealNetwork.h"
#include "FPSDemoPlayerState.h"
#include "FPSDemoCharacter.h"
#include "GameFramework/PlayerController.h"

AFPSDemoGameState::AFPSDemoGameState()
{
	MatchPhase = EMatchPhase::Warmup;
	RemainingTime = 0.f;
}

void AFPSDemoGameState::SetMatchPhase(EMatchPhase NewPhase)
{
	if (HasAuthority() && MatchPhase != NewPhase)
	{
		MatchPhase = NewPhase;
		OnRep_MatchPhase();
	}
}

void AFPSDemoGameState::SetRemainingTime(float NewTime)
{
	if (HasAuthority())
	{
		RemainingTime = NewTime;
	}
}

void AFPSDemoGameState::RefreshScoreboard()
{
	if (!HasAuthority())
	{
		return;
	}

	CachedScoreboard.Empty();

	for (APlayerState* PS : PlayerArray)
	{
		if (const AFPSDemoPlayerState* MyPS = Cast<AFPSDemoPlayerState>(PS))
		{
			FPlayerScoreRow Row;
			Row.PlayerName = MyPS->GetPlayerName();
			Row.Score = MyPS->GetScore();
			Row.Kills = MyPS->GetKills();
			Row.Deaths = MyPS->GetDeaths();
			Row.HeadShotRate = MyPS->GetHeadShotRate();
			CachedScoreboard.Add(Row);
		}
	}

	CachedScoreboard.Sort([](const FPlayerScoreRow& A, const FPlayerScoreRow& B)
		{
			if (FMath::IsNearlyEqual(A.Score, B.Score))
			{
				return A.Kills > B.Kills;
			}
			return A.Score > B.Score;
		});

	OnRep_ScoreboardRows();
}

void AFPSDemoGameState::PrepareSettlementResults()
{
	if (!HasAuthority())
	{
		return;
	}

	if (CachedScoreboard.Num() == 0)
	{
		RefreshScoreboard();
	}

	// 写入 TopPlayerNames（兼容旧逻辑）
	const int32 TotalPlayers = CachedScoreboard.Num();
	TopPlayerNames.SetNum(TotalPlayers);
	for (int32 Rank = 0; Rank < TotalPlayers; ++Rank)
	{
		TopPlayerNames[Rank] = CachedScoreboard[Rank].PlayerName;
	}

	OnRep_MatchPhase();
}

void AFPSDemoGameState::OnRep_MatchPhase()
{
	if (MatchPhase == EMatchPhase::Ended)
	{
		// 服务器端：遍历所有玩家 Controller 禁用输入
		if (HasAuthority())
		{
			for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			{
				if (APlayerController* PC = It->Get())
				{
					if (AFPSDemoCharacter* Char = Cast<AFPSDemoCharacter>(PC->GetPawn()))
					{
						Char->SetPlayerInputEnabled(false);
					}
				}
			}
		}
		else
		{
			// 客户端：只禁用本地玩家输入
			if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
			{
				if (AFPSDemoCharacter* Char = Cast<AFPSDemoCharacter>(PC->GetPawn()))
				{
					Char->SetPlayerInputEnabled(false);
				}
			}
		}

		if (CachedScoreboard.Num() > 0)
		{
			BP_OnMatchEnded(CachedScoreboard);
		}
	}
	else
	{
		// 比赛恢复（Warmup/InProgress）时重新启用所有玩家输入
		if (HasAuthority())
		{
			for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			{
				if (APlayerController* PC = It->Get())
				{
					if (AFPSDemoCharacter* Char = Cast<AFPSDemoCharacter>(PC->GetPawn()))
					{
						Char->SetPlayerInputEnabled(true);
					}
				}
			}
		}
		else
		{
			if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
			{
				if (AFPSDemoCharacter* Char = Cast<AFPSDemoCharacter>(PC->GetPawn()))
				{
					Char->SetPlayerInputEnabled(true);
				}
			}
		}
	}
}

void AFPSDemoGameState::OnRep_ScoreboardRows()
{
	OnScoreboardUpdated.Broadcast();
}

void AFPSDemoGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AFPSDemoGameState, MatchPhase);
	DOREPLIFETIME(AFPSDemoGameState, RemainingTime);
	DOREPLIFETIME(AFPSDemoGameState, CachedScoreboard);
	DOREPLIFETIME(AFPSDemoGameState, TopPlayerNames);
}
