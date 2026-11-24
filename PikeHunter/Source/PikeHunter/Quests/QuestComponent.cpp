// Pike Hunter - server-authoritative milestone and daily quests.

#include "Quests/QuestComponent.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"
#include "Progression/PlayerProfileComponent.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY(LogPikeQuest);

namespace QuestComponentPrivate
{
	int32 GetAutoTestMode()
	{
		if (const IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("pike.fishing.autotest")))
		{
			const int32 FromCVar = CVar->GetInt();
			if (FromCVar > 0)
			{
				return FromCVar;
			}
		}

		const FString Cmd = FCommandLine::Get();
		const FString Key = TEXT("pike.fishing.autotest");
		const int32 Idx = Cmd.Find(Key, ESearchCase::IgnoreCase);
		if (Idx != INDEX_NONE)
		{
			FString Number = Cmd.Mid(Idx + Key.Len()).TrimStart();
			if (Number.StartsWith(TEXT("=")))
			{
				Number.RightChopInline(1);
			}
			return FCString::Atoi(*Number);
		}
		return 0;
	}
}

UQuestComponent::UQuestComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(true);
}

void UQuestComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UQuestComponent, ReplicatedProgress);
}

void UQuestComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* OwnerActor = GetOwner();
	if (OwnerActor && OwnerActor->HasAuthority())
	{
		EnsureDaily();
		RebuildReplicatedProgress();
	}
}

void UQuestComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
}

void UQuestComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	DailyCheckAccumulator += DeltaTime;
	if (DailyCheckAccumulator >= 60.f)
	{
		DailyCheckAccumulator = 0.f;
		EnsureDaily();
	}
}

const UQuestCatalog* UQuestComponent::ResolveCatalog() const
{
	return Catalog ? Catalog.Get() : UQuestCatalog::Get();
}

bool UQuestComponent::IsQuestSystemEnabled() const
{
	const int32 Mode = QuestComponentPrivate::GetAutoTestMode();
	if (Mode <= 0)
	{
		return true;
	}
	return Mode == 34 || Mode == 35;
}

UPlayerProfileComponent* UQuestComponent::ResolveProfile() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UPlayerProfileComponent>() : nullptr;
}

void UQuestComponent::ResetQuests()
{
	Progress.Reset();
	CompletedQuests.Reset();
	DailyDay = 0;
	DailyIds.Reset();
	DailyCompleted.Reset();
	ReplicatedProgress.Reset();
}

void UQuestComponent::ApplyFromSave(
	const TMap<FName, int32>& InProgress,
	const TArray<FName>& InCompleted,
	int32 InDailyDay,
	const TArray<FName>& InDailyIds,
	const TArray<FName>& InDailyCompleted)
{
	Progress = InProgress;
	CompletedQuests = InCompleted;
	DailyDay = InDailyDay;
	DailyIds = InDailyIds;
	DailyCompleted = InDailyCompleted;
	EnsureDaily();
	RebuildReplicatedProgress();
}

void UQuestComponent::CopyToSave(
	TMap<FName, int32>& OutProgress,
	TArray<FName>& OutCompleted,
	int32& OutDailyDay,
	TArray<FName>& OutDailyIds,
	TArray<FName>& OutDailyCompleted) const
{
	OutProgress = Progress;
	OutCompleted = CompletedQuests;
	OutDailyDay = DailyDay;
	OutDailyIds = DailyIds;
	OutDailyCompleted = DailyCompleted;
}

int32 UQuestComponent::GetProgress(FName QuestId) const
{
	return Progress.FindRef(QuestId);
}

bool UQuestComponent::IsCompleted(FName QuestId) const
{
	if (CompletedQuests.Contains(QuestId) || DailyCompleted.Contains(QuestId))
	{
		return true;
	}
	return false;
}

void UQuestComponent::EnsureDaily()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	const int32 Today = UQuestCatalog::CurrentDayNumber();
	if (Today == DailyDay && DailyIds.Num() > 0)
	{
		return;
	}

	const UQuestCatalog* Cat = ResolveCatalog();
	UPlayerProfileComponent* Profile = ResolveProfile();
	const int32 Level = Profile ? Profile->GetLevel() : 1;

	// Wipe daily progress keys for the previous set.
	for (const FName& Id : DailyIds)
	{
		Progress.Remove(Id);
	}

	DailyDay = Today;
	DailyCompleted.Reset();
	DailyIds = UQuestCatalog::PickDailyQuests(Cat, Today, Level, 3);

	for (const FName& Id : DailyIds)
	{
		Progress.Add(Id, 0);
	}

	UE_LOG(LogPikeQuest, Log, TEXT("Quest: daily refreshed day=%d level=%d count=%d"),
		DailyDay, Level, DailyIds.Num());

	RebuildReplicatedProgress();
}

bool UQuestComponent::IsQuestActive(const FQuestDef& Def) const
{
	if (Def.QuestId.IsNone())
	{
		return false;
	}

	const UPlayerProfileComponent* Profile = ResolveProfile();
	const int32 Level = Profile ? Profile->GetLevel() : 1;
	if (Level < Def.MinLevel)
	{
		return false;
	}

	if (Def.bDaily)
	{
		return DailyIds.Contains(Def.QuestId) && !DailyCompleted.Contains(Def.QuestId);
	}

	return !CompletedQuests.Contains(Def.QuestId);
}

bool UQuestComponent::MatchesCatch(
	const FQuestDef& Def,
	const FCaughtFish& Fish,
	ECatchDecision Decision,
	int32 CoinsEarned,
	int32& OutAmount) const
{
	OutAmount = 0;

	switch (Def.Kind)
	{
	case EQuestKind::CatchAny:
		OutAmount = 1;
		return true;

	case EQuestKind::CatchSpecies:
		if (!Def.SpeciesId.IsNone() && Fish.SpeciesId == Def.SpeciesId)
		{
			OutAmount = 1;
			return true;
		}
		return false;

	case EQuestKind::CatchMinLength:
		if (Fish.LengthCm + KINDA_SMALL_NUMBER < Def.MinLengthCm)
		{
			return false;
		}
		if (!Def.SpeciesId.IsNone() && Fish.SpeciesId != Def.SpeciesId)
		{
			return false;
		}
		OutAmount = 1;
		return true;

	case EQuestKind::Release:
		if (Decision == ECatchDecision::Release)
		{
			OutAmount = 1;
			return true;
		}
		return false;

	case EQuestKind::Trophy:
		if (Decision == ECatchDecision::Trophy)
		{
			OutAmount = 1;
			return true;
		}
		return false;

	case EQuestKind::EarnCoins:
		if (Decision == ECatchDecision::Sell && CoinsEarned > 0)
		{
			OutAmount = CoinsEarned;
			return true;
		}
		return false;

	default:
		return false;
	}
}

void UQuestComponent::CompleteQuest(const FQuestDef& Def)
{
	UPlayerProfileComponent* Profile = ResolveProfile();
	if (!Profile)
	{
		return;
	}

	if (Def.bDaily)
	{
		DailyCompleted.AddUnique(Def.QuestId);
	}
	else
	{
		CompletedQuests.AddUnique(Def.QuestId);
	}

	Progress.Add(Def.QuestId, Def.Target);

	Profile->ApplyQuestReward(Def.RewardMoney, Def.RewardXp);
	Profile->ShowHudMessage(FText::Format(
		NSLOCTEXT("Quest", "CompleteMsg", "Quest complete: {0}  +{1} coins  +{2} xp"),
		Def.Title,
		FText::AsNumber(Def.RewardMoney),
		FText::AsNumber(Def.RewardXp)));

	UE_LOG(LogPikeQuest, Log, TEXT("Quest: complete %s +%d coins +%d xp"),
		*Def.QuestId.ToString(), Def.RewardMoney, Def.RewardXp);

	Profile->SaveProfile();
}

void UQuestComponent::TryAdvanceQuest(const FQuestDef& Def, int32 Amount)
{
	if (Amount <= 0 || !IsQuestActive(Def))
	{
		return;
	}

	const int32 Prev = Progress.FindRef(Def.QuestId);
	const int32 Next = FMath::Min(Prev + Amount, Def.Target);
	Progress.Add(Def.QuestId, Next);

	if (Next >= Def.Target)
	{
		CompleteQuest(Def);
	}
}

void UQuestComponent::OnCatchDecided(const FCaughtFish& Fish, ECatchDecision Decision, int32 CoinsEarned)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	if (!IsQuestSystemEnabled())
	{
		return;
	}

	EnsureDaily();

	const UQuestCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return;
	}

	// All decisions advance CatchAny / CatchSpecies / CatchMinLength.
	// Release and Trophy also advance their kinds; EarnCoins only on Sell.
	for (const FQuestDef& Def : Cat->Quests)
	{
		if (!IsQuestActive(Def))
		{
			continue;
		}

		int32 Amount = 0;
		bool bMatch = false;

		switch (Def.Kind)
		{
		case EQuestKind::CatchAny:
		case EQuestKind::CatchSpecies:
		case EQuestKind::CatchMinLength:
			bMatch = MatchesCatch(Def, Fish, Decision, CoinsEarned, Amount);
			break;

		case EQuestKind::Release:
			if (Decision == ECatchDecision::Release)
			{
				bMatch = MatchesCatch(Def, Fish, Decision, CoinsEarned, Amount);
			}
			break;

		case EQuestKind::Trophy:
			if (Decision == ECatchDecision::Trophy)
			{
				bMatch = MatchesCatch(Def, Fish, Decision, CoinsEarned, Amount);
			}
			break;

		case EQuestKind::EarnCoins:
			if (Decision == ECatchDecision::Sell)
			{
				bMatch = MatchesCatch(Def, Fish, Decision, CoinsEarned, Amount);
			}
			break;
		}

		if (bMatch)
		{
			TryAdvanceQuest(Def, Amount);
		}
	}

	RebuildReplicatedProgress();
}

void UQuestComponent::RebuildReplicatedProgress()
{
	ReplicatedProgress.Reset();

	const UQuestCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return;
	}

	auto AddEntry = [this, Cat](FName Id)
	{
		const FQuestDef* Def = Cat->Find(Id);
		if (!Def)
		{
			return;
		}

		FQuestProgressEntry Entry;
		Entry.QuestId = Id;
		Entry.Target = Def->Target;
		Entry.bDaily = Def->bDaily;
		Entry.bCompleted = IsCompleted(Id);
		Entry.Progress = Entry.bCompleted ? Def->Target : Progress.FindRef(Id);
		ReplicatedProgress.Add(Entry);
	};

	for (const FName& Id : DailyIds)
	{
		AddEntry(Id);
	}

	const UPlayerProfileComponent* Profile = ResolveProfile();
	const int32 Level = Profile ? Profile->GetLevel() : 1;

	for (const FQuestDef& Def : Cat->Quests)
	{
		if (Def.bDaily)
		{
			continue;
		}
		if (Level < Def.MinLevel)
		{
			continue;
		}
		// Show open milestones; completed ones stay visible as Done briefly via menu helper.
		if (!CompletedQuests.Contains(Def.QuestId))
		{
			AddEntry(Def.QuestId);
		}
	}
}

TArray<FQuestProgressEntry> UQuestComponent::GetDailyMenuEntries() const
{
	TArray<FQuestProgressEntry> Result;
	const UQuestCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return Result;
	}

	for (const FName& Id : DailyIds)
	{
		const FQuestDef* Def = Cat->Find(Id);
		if (!Def)
		{
			continue;
		}
		FQuestProgressEntry Entry;
		Entry.QuestId = Id;
		Entry.Target = Def->Target;
		Entry.bDaily = true;
		Entry.bCompleted = DailyCompleted.Contains(Id) || CompletedQuests.Contains(Id);
		Entry.Progress = Entry.bCompleted ? Def->Target : Progress.FindRef(Id);
		Result.Add(Entry);
	}
	return Result;
}

TArray<FQuestProgressEntry> UQuestComponent::GetMilestoneMenuEntries(int32 MaxCount) const
{
	TArray<FQuestProgressEntry> Open;
	TArray<FQuestProgressEntry> Done;
	const UQuestCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return Open;
	}

	const UPlayerProfileComponent* Profile = ResolveProfile();
	const int32 Level = Profile ? Profile->GetLevel() : 1;

	for (const FQuestDef& Def : Cat->Quests)
	{
		if (Def.bDaily || Level < Def.MinLevel)
		{
			continue;
		}

		FQuestProgressEntry Entry;
		Entry.QuestId = Def.QuestId;
		Entry.Target = Def.Target;
		Entry.bDaily = false;
		Entry.bCompleted = CompletedQuests.Contains(Def.QuestId);
		Entry.Progress = Entry.bCompleted ? Def.Target : Progress.FindRef(Def.QuestId);

		if (Entry.bCompleted)
		{
			Done.Add(Entry);
		}
		else
		{
			Open.Add(Entry);
		}
	}

	// Nearest to completion first (highest Progress/Target ratio, then higher absolute progress).
	Open.Sort([](const FQuestProgressEntry& A, const FQuestProgressEntry& B)
	{
		const float Ra = (A.Target > 0) ? static_cast<float>(A.Progress) / static_cast<float>(A.Target) : 0.f;
		const float Rb = (B.Target > 0) ? static_cast<float>(B.Progress) / static_cast<float>(B.Target) : 0.f;
		if (!FMath::IsNearlyEqual(Ra, Rb))
		{
			return Ra > Rb;
		}
		return A.Progress > B.Progress;
	});

	TArray<FQuestProgressEntry> Result;
	Result.Reserve(MaxCount);
	for (const FQuestProgressEntry& E : Open)
	{
		if (Result.Num() >= MaxCount)
		{
			break;
		}
		Result.Add(E);
	}
	// Fill remaining slots with recent completed (end of CompletedQuests).
	for (int32 i = Done.Num() - 1; i >= 0 && Result.Num() < MaxCount; --i)
	{
		Result.Add(Done[i]);
	}
	return Result;
}

TArray<FQuestProgressEntry> UQuestComponent::GetSelectableMenuEntries() const
{
	TArray<FQuestProgressEntry> Result = GetDailyMenuEntries();
	Result.Append(GetMilestoneMenuEntries(10));
	return Result;
}
