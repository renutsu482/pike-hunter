// Pike Hunter - default equipment catalog (CDO defaults; no asset required).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Equipment/EquipmentTypes.h"
#include "EquipmentCatalog.generated.h"

/**
 * Built-in list of rods, reels, lines and lures.
 * Leave Inventory without an override to use GetDefault<UEquipmentCatalog>().
 */
UCLASS(BlueprintType)
class UEquipmentCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	UEquipmentCatalog();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment")
	TArray<FEquipmentDef> Items;

	/** CDO catalog used when no asset is assigned. */
	static const UEquipmentCatalog* Get();

	const FEquipmentDef* Find(FName Id) const;

	TArray<const FEquipmentDef*> GetByCategory(EEquipmentCategory Category) const;

	/** First Price==0 item in the category (starter gear). */
	FName GetStarterId(EEquipmentCategory Category) const;
};
