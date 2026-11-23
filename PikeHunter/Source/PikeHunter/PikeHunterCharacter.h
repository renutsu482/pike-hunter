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
class UFishingComponent;
class UPlayerProfileComponent;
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

protected:

	/** Set up input action bindings */
	virtual void SetupPlayerInputComponent(UInputComponent* InputComponent) override;
	

public:

	/** Returns the first person mesh **/
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }

	/** Returns first person camera component **/
	UCameraComponent* GetFirstPersonCameraComponent() const { return FirstPersonCameraComponent; }

};

