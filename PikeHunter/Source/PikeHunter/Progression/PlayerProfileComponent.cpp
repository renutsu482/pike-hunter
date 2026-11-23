// Pike Hunter - server-authoritative player money, XP, level and trophies.

#include "Progression/PlayerProfileComponent.h"
#include "Fishing/FishData.h"
#include "Progression/ProfileHUDWidget.h"
#include "Progression/ProgressionData.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY(LogPikeProfile);

namespace PlayerProfilePrivate
{
	float RarityMultiplier(const TArray<float>& Values, EFishRarity Rarity, float Fallback)
	{
		const int32 Index = static_cast<int32>(Rarity);
		if (Values.IsValidIndex(Index))
		{
			return Values[Index];
		}
		return Fallback;
	}
}

UPlayerProfileComponent::UPlayerProfileComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UPlayerProfileComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UPlayerProfileComponent, Money);
	DOREPLIFETIME(UPlayerProfileComponent, Xp);
	DOREPLIFETIME(UPlayerProfileComponent, Level);
	DOREPLIFETIME(UPlayerProfileComponent, TotalCatches);
	DOREPLIFETIME(UPlayerProfileComponent, BestLengthCm);
	DOREPLIFETIME(UPlayerProfileComponent, Trophies);
}

void UPlayerProfileComponent::BeginPlay()
{
	Super::BeginPlay();

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		const UProgressionData* Data = ResolveProgressionData();
		if (Data && Money == 0 && Xp == 0 && Level <= 1 && TotalCatches == 0)
		{
			Money = Data->StartingMoney;
			Level = 1;
			PreviousReplicatedLevel = Level;
		}
	}

	PreviousReplicatedLevel = Level;

	if (!FApp::CanEverRender())
	{
		return;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !OwnerPawn->IsLocallyControlled())
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController());
	if (!PC)
	{
		return;
	}

	ProfileHUD = CreateWidget<UProfileHUDWidget>(PC);
	if (ProfileHUD)
	{
		ProfileHUD->SetProfileComponent(this);
		ProfileHUD->AddToViewport();
	}
}

void UPlayerProfileComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ProfileHUD)
	{
		ProfileHUD->RemoveFromParent();
		ProfileHUD = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

const UProgressionData* UPlayerProfileComponent::ResolveProgressionData() const
{
	return ProgressionData ? ProgressionData.Get() : GetDefault<UProgressionData>();
}

int32 UPlayerProfileComponent::ComputeSalePrice(const FCaughtFish& Fish, const UFishData& FishData)
{
	const float Mult = PlayerProfilePrivate::RarityMultiplier(FishData.RarityPriceMultiplier, Fish.Rarity, 1.f);
	return FMath::RoundToInt(Fish.WeightKg * FishData.PricePerKg * Mult);
}

int32 UPlayerProfileComponent::ComputeXp(const FCaughtFish& Fish, const UFishData& FishData)
{
	const float Mult = PlayerProfilePrivate::RarityMultiplier(FishData.RarityXpMultiplier, Fish.Rarity, 1.f);
	return FMath::RoundToInt((FishData.BaseXp + Fish.LengthCm * FishData.XpPerCm) * Mult);
}

int32 UPlayerProfileComponent::ComputeLevelFromXp(int32 TotalXp) const
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data)
	{
		return 1;
	}

	int32 ComputedLevel = 1;
	int32 Remaining = FMath::Max(TotalXp, 0);
	while (ComputedLevel < Data->MaxLevel)
	{
		const int32 Need = Data->XpToNextLevel(ComputedLevel);
		if (Remaining < Need)
		{
			break;
		}
		Remaining -= Need;
		++ComputedLevel;
	}
	return ComputedLevel;
}

int32 UPlayerProfileComponent::GetXpToNextLevel() const
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data || Level >= Data->MaxLevel)
	{
		return 0;
	}
	return Data->XpToNextLevel(Level);
}

int32 UPlayerProfileComponent::GetXpIntoCurrentLevel() const
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data)
	{
		return 0;
	}

	int32 Remaining = FMath::Max(Xp, 0);
	for (int32 L = 1; L < Level; ++L)
	{
		Remaining -= Data->XpToNextLevel(L);
	}
	return FMath::Max(Remaining, 0);
}

void UPlayerProfileComponent::RecordCatch(const FCaughtFish& Fish)
{
	TotalCatches += 1;
	BestLengthCm = FMath::Max(BestLengthCm, Fish.LengthCm);
}

void UPlayerProfileComponent::GrantXp(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}

	Xp += Amount;
	const int32 NewLevel = ComputeLevelFromXp(Xp);
	if (NewLevel > Level)
	{
		Level = NewLevel;
		PreviousReplicatedLevel = Level;
		UE_LOG(LogPikeProfile, Log, TEXT("Profile: LEVEL UP -> %d"), Level);
		OnLevelUp.Broadcast(Level);
	}
}

void UPlayerProfileComponent::ApplySale(const FCaughtFish& Fish, const UFishData& FishData)
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data)
	{
		return;
	}

	const int32 Coins = ComputeSalePrice(Fish, FishData);
	const int32 BaseXp = ComputeXp(Fish, FishData);
	const int32 AwardedXp = FMath::RoundToInt(static_cast<float>(BaseXp) * Data->SellXpFactor);

	Money += Coins;
	RecordCatch(Fish);
	GrantXp(AwardedXp);

	UE_LOG(LogPikeProfile, Log, TEXT("Profile: sold %s %.0f cm +%d coins +%d xp -> money=%d xp=%d level=%d"),
		*Fish.SpeciesName.ToString(),
		Fish.LengthCm,
		Coins,
		AwardedXp,
		Money,
		Xp,
		Level);
}

bool UPlayerProfileComponent::ApplyTrophy(const FCaughtFish& Fish, const UFishData& FishData)
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data)
	{
		return false;
	}

	if (Trophies.Num() >= Data->TrophyCapacity)
	{
		int32 SmallestIndex = 0;
		float SmallestLength = Trophies[0].LengthCm;
		for (int32 i = 1; i < Trophies.Num(); ++i)
		{
			if (Trophies[i].LengthCm < SmallestLength)
			{
				SmallestLength = Trophies[i].LengthCm;
				SmallestIndex = i;
			}
		}

		if (Fish.LengthCm <= SmallestLength)
		{
			return false;
		}

		Trophies.RemoveAt(SmallestIndex);
	}

	Trophies.Add(Fish);

	const int32 BaseXp = ComputeXp(Fish, FishData);
	const int32 AwardedXp = FMath::RoundToInt(static_cast<float>(BaseXp) * Data->TrophyXpFactor);
	RecordCatch(Fish);
	GrantXp(AwardedXp);

	UE_LOG(LogPikeProfile, Log, TEXT("Profile: trophy %s %.0f cm +%d xp (%d/%d) -> xp=%d level=%d"),
		*Fish.SpeciesName.ToString(),
		Fish.LengthCm,
		AwardedXp,
		Trophies.Num(),
		Data->TrophyCapacity,
		Xp,
		Level);

	return true;
}

void UPlayerProfileComponent::ApplyRelease(const FCaughtFish& Fish, const UFishData& FishData)
{
	const UProgressionData* Data = ResolveProgressionData();
	if (!Data)
	{
		return;
	}

	const int32 BaseXp = ComputeXp(Fish, FishData);
	const int32 AwardedXp = FMath::RoundToInt(static_cast<float>(BaseXp) * Data->ReleaseXpFactor);
	RecordCatch(Fish);
	GrantXp(AwardedXp);

	UE_LOG(LogPikeProfile, Log, TEXT("Profile: released %s %.0f cm +%d xp -> xp=%d level=%d"),
		*Fish.SpeciesName.ToString(),
		Fish.LengthCm,
		AwardedXp,
		Xp,
		Level);
}

void UPlayerProfileComponent::OnRep_Level()
{
	if (Level > PreviousReplicatedLevel)
	{
		OnLevelUp.Broadcast(Level);
	}
	PreviousReplicatedLevel = Level;
}
