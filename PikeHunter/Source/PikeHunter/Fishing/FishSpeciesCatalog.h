// Pike Hunter - built-in fish species list (CDO defaults; no asset required).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "FishSpeciesCatalog.generated.h"

class UFishData;

/**
 * Catalog of catchable species. Leave empty references to use GetDefault<UFishSpeciesCatalog>().
 */
UCLASS(BlueprintType)
class UFishSpeciesCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UFishSpeciesCatalog();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Species")
	TArray<TObjectPtr<UFishData>> Species;

	/** CDO catalog used when no asset is assigned. */
	static const UFishSpeciesCatalog* Get();

	/** Find by SpeciesId, or nullptr if unknown. */
	const UFishData* Find(FName InSpeciesId) const;
};
