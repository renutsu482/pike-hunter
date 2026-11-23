// Pike Hunter - progression / economy tuning data asset.

#include "Progression/ProgressionData.h"

int32 UProgressionData::XpToNextLevel(int32 Level) const
{
	const int32 SafeLevel = FMath::Max(Level, 1);
	return FMath::RoundToInt(XpBase * FMath::Pow(static_cast<float>(SafeLevel), XpExponent));
}
