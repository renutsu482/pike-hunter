// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "PikeHunterCharacter.generated.h"

class UInputComponent;
class USkeletalMeshComponent;
class UCameraComponent;
class UInputAction;
class UBoatRiderComponent;
class UFishingComponent;
class UInventoryComponent;
class UPlayerProfileComponent;
class UQuestComponent;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

/**
 *  A basic first person character
 */
UCLASS(abstract)
class APikeHunterCharacter : public ACharacter
{
	GENERATED_BODY()

	/** Pawn mesh: first person view (arms; seen only by self) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	USkeletalMeshComponent* FirstPersonMesh;

	/** First person camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FirstPersonCameraComponent;

	/** Handles charging, casting and reeling in (server authoritative) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fishing", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UFishingComponent> FishingComponent;

	/** Money, XP, level and trophies (server authoritative) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Progression", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPlayerProfileComponent> PlayerProfile;

	/** Owned / equipped gear and Tab inventory menu (server authoritative loadout) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Equipment", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInventoryComponent> InventoryComponent;

	/** Milestone and daily quests (server authoritative) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Quests", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UQuestComponent> QuestComponent;

	/** Board / drive / leave boats (server authoritative) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boats", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBoatRiderComponent> BoatRiderComponent;

protected:

	/** Cast Input Action (hold to charge, release to cast) */
	UPROPERTY(EditAnywhere, Category ="Input")
	TObjectPtr<UInputAction> CastAction;

	/** Reel In Input Action (hold while fighting) */
	UPROPERTY(EditAnywhere, Category ="Input")
	TObjectPtr<UInputAction> ReelAction;

	/** Raise drag one step (assigned in editor later). */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> DragUpAction;

	/** Lower drag one step (assigned in editor later). */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> DragDownAction;

	/** Sell the landed fish on the catch screen (assigned in editor later). */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> SellFishAction;

	/** Put the landed fish in the trophy room (assigned in editor later). */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> TrophyFishAction;

	/** Release the landed fish on the catch screen (assigned in editor later). */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> ReleaseFishAction;

	/** Toggle inventory menu (Tab). Empty skips binding. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> InventoryAction;

	/** Inventory menu navigate up. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MenuUpAction;

	/** Inventory menu navigate down. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MenuDownAction;

	/** Inventory menu previous category. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MenuLeftAction;

	/** Inventory menu next category. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MenuRightAction;

	/** Inventory menu equip / confirm. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MenuConfirmAction;

	/** Inventory menu close. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MenuBackAction;

	/** Switch inventory/shop page backward (Q / LB). Empty skips binding. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MenuPagePrevAction;

	/** Switch inventory/shop page forward (E / RB). Empty skips binding. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> MenuPageNextAction;

	/** Board / leave boat at a dock (assigned in editor later). Empty skips binding. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> InteractAction;

	/** Jump Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* JumpAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	class UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	class UInputAction* MouseLookAction;
	
public:
	APikeHunterCharacter();

protected:

	/** True when the local inventory menu is open (blocks gameplay input). */
	bool IsInventoryMenuOpen() const;

	/** Called from Input Actions for movement input */
	void MoveInput(const FInputActionValue& Value);

	/** Called from Input Actions for looking input */
	void LookInput(const FInputActionValue& Value);

	/** Handles aim inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoAim(float Yaw, float Pitch);

	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles jump start inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** Handles jump end inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

	void OnInventoryPressed();
	void OnMenuUp();
	void OnMenuDown();
	void OnMenuLeft();
	void OnMenuRight();
	void OnMenuConfirm();
	void OnMenuBack();
	void OnMenuPagePrev();
	void OnMenuPageNext();

	void OnCastStarted();
	void OnCastCompleted();
	void OnReelStarted();
	void OnReelCompleted();
	void OnDragUp();
	void OnDragDown();
	void OnSellFish();
	void OnTrophyFish();
	void OnReleaseFish();
	void OnInteractPressed();

protected:

	/** Set up input action bindings */
	virtual void SetupPlayerInputComponent(UInputComponent* InputComponent) override;
	

public:

	/** Returns the first person mesh **/
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }

	/** Returns first person camera component **/
	UCameraComponent* GetFirstPersonCameraComponent() const { return FirstPersonCameraComponent; }

};
