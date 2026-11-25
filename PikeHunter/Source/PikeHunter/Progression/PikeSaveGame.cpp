// Pike Hunter - versioned USaveGame for the player profile.

#include "Progression/PikeSaveGame.h"

const FString UPikeSaveGame::DefaultSlotName = TEXT("Profile");
const FString UPikeSaveGame::AutoTestSlotName = TEXT("AutoTest_Profile");
const FString UPikeSaveGame::AutoTestNetHostSlotName = TEXT("AutoTest_Net_Host");
const FString UPikeSaveGame::AutoTestNetClientSlotName = TEXT("AutoTest_Net_Client");

FString UPikeSaveGame::MakeAutoTestNetClientSlotName(int32 ClientIndex)
{
	const int32 Safe = FMath::Max(1, ClientIndex);
	if (Safe <= 1)
	{
		return AutoTestNetClientSlotName;
	}
	return FString::Printf(TEXT("%s_%d"), *AutoTestNetClientSlotName, Safe);
}
