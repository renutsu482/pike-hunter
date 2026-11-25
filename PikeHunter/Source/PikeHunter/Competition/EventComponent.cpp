// Pike Hunter - server-authoritative weekly challenges and seasons.

#include "Competition/EventComponent.h"
#include "Competition/CatchValidator.h"
#include "Competition/EventSchedule.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Net/UnrealNetwork.h"
#include "Progression/PlayerProfileComponent.h"

DEFINE_LOG_CATEGORY(LogPikeEvent);

#if !UE_BUILD_SHIPPING
bool UEventComponent::bFeaturedSellTestEnabled = false;
#endif

namespace EventComponentPrivate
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

UEventComponent::UEventComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(true);
}

void UEventComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UEventComponent, SeasonIndex);
	DOREPLIFETIME(UEventComponent, SeasonPoints);
	DOREPLIFETIME(UEventComponent, WeekIndex);
	DOREPLIFETIME(UEventComponent, WeeklyProgress);
	DOREPLIFETIME(UEventComponent, bWeeklyDone);
	DOREPLIFETIME(UEventComponent, LastSeasonRewardCoins);
	DOREPLIFETIME(UEventComponent, LastSeasonRewardTier);
}

void UEventComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* OwnerActor = GetOwner();
	if (OwnerActor && OwnerActor->HasAuthority())
	{
		RefreshForNow();
	}
}

void UEventComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	RefreshAccumulator += DeltaTime;
	if (RefreshAccumulator >= 60.f)
	{
		RefreshAccumulator = 0.f;
		RefreshForNow();
	}
}

const UEventCatalog* UEventComponent::ResolveCatalog() const
{
	return Catalog ? Catalog.Get() : UEventCatalog::Get();
}

bool UEventComponent::IsEventSystemEnabled() const
{
	const int32 Mode = EventComponentPrivate::GetAutoTestMode();
	if (Mode <= 0)
	{
		return true;
	}
	return Mode == 49 || Mode == 50;
}

bool UEventComponent::IsFeaturedSellEnabled() const
{
	if (!IsEventSystemEnabled())
	{
		return false;
	}
	const int32 Mode = EventComponentPrivate::GetAutoTestMode();
	if (Mode <= 0)
	{
		return true;
	}
#if !UE_BUILD_SHIPPING
	return bFeaturedSellTestEnabled;
#else
	return false;
#endif
}

UPlayerProfileComponent* UEventComponent::ResolveProfile() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UPlayerProfileComponent>() : nullptr;
}

FName UEventComponent::GetFeaturedSpeciesId() const
{
	const UEventCatalog* Cat = ResolveCatalog();
	return Cat ? Cat->FeaturedSpeciesForWeek(WeekIndex) : NAME_None;
}

const FWeeklyChallengeDef* UEventComponent::GetCurrentChallenge() const
{
	const UEventCatalog* Cat = ResolveCatalog();
	return Cat ? Cat->ChallengeForWeek(WeekIndex) : nullptr;
}

ESeasonTier UEventComponent::GetCurrentTier() const
{
	const UEventCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return ESeasonTier::None;
	}
	return UEventCatalog::TierForPoints(Cat->SeasonTiers, SeasonPoints);
}

int32 UEventComponent::GetNextTierThreshold() const
{
	const UEventCatalog* Cat = ResolveCatalog();
	if (!Cat)
	{
		return 0;
	}
	const FSeasonTierDef& T = Cat->SeasonTiers;
	const ESeasonTier Tier = GetCurrentTier();
	switch (Tier)
	{
	case ESeasonTier::None: return T.BronzePoints;
	case ESeasonTier::Bronze: return T.SilverPoints;
	case ESeasonTier::Silver: return T.GoldPoints;
	case ESeasonTier::Gold: return T.LegendPoints;
	default: return T.LegendPoints;
	}
}

void UEventComponent::ResetEvents()
{
	const int64 Now = FEventSchedule::NowUnix();
	const int32 W = FEventSchedule::WeekIndex(Now);
	SeasonIndex = FEventSchedule::SeasonIndex(W);
	WeekIndex = W;
	SeasonPoints = 0;
	WeeklyProgress = 0;
	bWeeklyDone = false;
	LastSeasonRewardCoins = 0;
	LastSeasonRewardTier = ESeasonTier::None;
}

void UEventComponent::ApplyFromSave(
	int32 InSeasonIndex,
	int32 InSeasonPoints,
	int32 InWeekIndex,
	int32 InWeeklyProgress,
	bool bInWeeklyDone,
	int32 InLastSeasonRewardCoins,
	ESeasonTier InLastSeasonRewardTier)
{
	SeasonIndex = InSeasonIndex;
	SeasonPoints = InSeasonPoints;
	WeekIndex = InWeekIndex;
	WeeklyProgress = InWeeklyProgress;
	bWeeklyDone = bInWeeklyDone;
	LastSeasonRewardCoins = InLastSeasonRewardCoins;
	LastSeasonRewardTier = InLastSeasonRewardTier;
	RefreshForNow();
}

void UEventComponent::CopyToSave(
	int32& OutSeasonIndex,
	int32& OutSeasonPoints,
	int32& OutWeekIndex,
	int32& OutWeeklyProgress,
	bool& bOutWeeklyDone,
	int32& OutLastSeasonRewardCoins) const
{
	OutSeasonIndex = SeasonIndex;
	OutSeasonPoints = SeasonPoints;
	OutWeekIndex = WeekIndex;
	OutWeeklyProgress = WeeklyProgress;
	bOutWeeklyDone = bWeeklyDone;
	OutLastSeasonRewardCoins = LastSeasonRewardCoins;
}

void UEventComponent::RefreshForNow()
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	const int64 Now = FEventSchedule::NowUnix();
	const int32 NowWeek = FEventSchedule::WeekIndex(Now);
	const int32 NowSeason = FEventSchedule::SeasonIndex(NowWeek);

	bool bDirty = false;

	if (NowSeason != SeasonIndex)
	{
		const UEventCatalog* Cat = ResolveCatalog();
		const ESeasonTier Tier = Cat
			? UEventCatalog::TierForPoints(Cat->SeasonTiers, SeasonPoints)
			: ESeasonTier::None;
		const int32 Reward = Cat ? UEventCatalog::RewardCoinsForTier(Cat->SeasonTiers, Tier) : 0;

		LastSeasonRewardTier = Tier;
		LastSeasonRewardCoins = Reward;

		if (Reward > 0)
		{
			if (UPlayerProfileComponent* Profile = ResolveProfile())
			{
				Profile->ApplyQuestReward(Reward, 0);
				Profile->ShowHudMessage(FText::Format(
					NSLOCTEXT("Event", "SeasonReward", "Season reward: {0}, +{1} coins"),
					UEventCatalog::TierDisplayName(Tier),
					FText::AsNumber(Reward)));
			}
			UE_LOG(LogPikeEvent, Log, TEXT("Season rollover: tier=%d reward=%d (from season %d pts=%d)"),
				static_cast<int32>(Tier), Reward, SeasonIndex, SeasonPoints);
		}
		else
		{
			UE_LOG(LogPikeEvent, Log, TEXT("Season rollover: no tier reward (season %d pts=%d)"),
				SeasonIndex, SeasonPoints);
		}

		SeasonPoints = 0;
		SeasonIndex = NowSeason;
		bDirty = true;
	}

	if (NowWeek != WeekIndex)
	{
		UE_LOG(LogPikeEvent, Log, TEXT("Week rollover: %d -> %d (progress reset, season pts=%d)"),
			WeekIndex, NowWeek, SeasonPoints);
		WeekIndex = NowWeek;
		WeeklyProgress = 0;
		bWeeklyDone = false;
		bDirty = true;
	}

	// First-time / unset: seed indices without treating as rollover.
	if (SeasonIndex < 0)
	{
		SeasonIndex = NowSeason;
		bDirty = true;
	}
	if (WeekIndex < 0)
	{
		WeekIndex = NowWeek;
		WeeklyProgress = 0;
		bWeeklyDone = false;
		bDirty = true;
	}

	if (bDirty)
	{
		if (UPlayerProfileComponent* Profile = ResolveProfile())
		{
			Profile->SaveProfile();
		}
	}
}

void UEventComponent::AddSeasonPoints(int32 Amount)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority() || Amount == 0)
	{
		return;
	}
	if (!IsEventSystemEnabled())
	{
		return;
	}

	RefreshForNow();
	SeasonPoints = FMath::Max(0, SeasonPoints + Amount);
	UE_LOG(LogPikeEvent, Log, TEXT("AddSeasonPoints %+d -> %d"), Amount, SeasonPoints);

	if (UPlayerProfileComponent* Profile = ResolveProfile())
	{
		Profile->SaveProfile();
	}
}

int32 UEventComponent::ProgressDeltaForCatch(const FWeeklyChallengeDef& Def, const FCatchRecord& Rec) const
{
	switch (Def.Kind)
	{
	case EChallengeKind::CatchCount:
		if (!Def.SpeciesId.IsNone() && Rec.SpeciesId != Def.SpeciesId)
		{
			return 0;
		}
		return 1;

	case EChallengeKind::CatchCountMinLength:
		if (!Def.SpeciesId.IsNone() && Rec.SpeciesId != Def.SpeciesId)
		{
			return 0;
		}
		if (Rec.LengthCm + KINDA_SMALL_NUMBER < Def.MinLengthCm)
		{
			return 0;
		}
		return 1;

	case EChallengeKind::TotalLength:
		if (!Def.SpeciesId.IsNone() && Rec.SpeciesId != Def.SpeciesId)
		{
			return 0;
		}
		return FMath::Max(0, FMath::RoundToInt(Rec.LengthCm));

	case EChallengeKind::ZoneCatches:
		if (Rec.ZoneId.IsNone())
		{
			return 0;
		}
		if (!Def.SpeciesId.IsNone() && Rec.SpeciesId != Def.SpeciesId)
		{
			return 0;
		}
		return 1;

	default:
		return 0;
	}
}

void UEventComponent::CompleteWeeklyChallenge(const FWeeklyChallengeDef& Def)
{
	if (bWeeklyDone)
	{
		return;
	}
	bWeeklyDone = true;
	SeasonPoints += Def.SeasonPoints;

	UE_LOG(LogPikeEvent, Log, TEXT("Weekly challenge complete: %s +%d season pts (total %d)"),
		*Def.Id.ToString(), Def.SeasonPoints, SeasonPoints);

	if (UPlayerProfileComponent* Profile = ResolveProfile())
	{
		Profile->ShowHudMessage(FText::Format(
			NSLOCTEXT("Event", "WeeklyComplete", "Weekly challenge complete! +{0} season points"),
			FText::AsNumber(Def.SeasonPoints)));
		Profile->SaveProfile();
	}
}

void UEventComponent::OnVerifiedCatch(const FCatchRecord& Rec)
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}
	if (!IsEventSystemEnabled())
	{
		return;
	}

	RefreshForNow();

	if (bWeeklyDone)
	{
		return;
	}

	const FWeeklyChallengeDef* Def = GetCurrentChallenge();
	if (!Def)
	{
		return;
	}

	const int32 Delta = ProgressDeltaForCatch(*Def, Rec);
	if (Delta <= 0)
	{
		return;
	}

	WeeklyProgress += Delta;
	UE_LOG(LogPikeEvent, Log, TEXT("Weekly progress %s: %d / %d (+%d)"),
		*Def->Id.ToString(), WeeklyProgress, Def->Target, Delta);

	if (WeeklyProgress >= Def->Target)
	{
		WeeklyProgress = Def->Target;
		CompleteWeeklyChallenge(*Def);
	}
	else if (UPlayerProfileComponent* Profile = ResolveProfile())
	{
		Profile->SaveProfile();
	}
}
