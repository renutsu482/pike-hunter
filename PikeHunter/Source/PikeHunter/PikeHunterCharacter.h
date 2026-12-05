// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "PikeHunterCharacter.generated.h"

class UInputComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UCameraComponent;
class UInputAction;
class UBoatRiderComponent;
class UCatchEffectsComponent;
class UEventComponent;
class UFishingComponent;
class UFishingLineComponent;
class UInventoryComponent;
class UMainMenuWidget;
class UPlayerProfileComponent;
class UQuestComponent;
class URodBendComponent;
class UUnderwaterViewComponent;
enum class ETournamentRewardKind : uint8;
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

	/** Weekly challenges and seasons (server authoritative) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Competition", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UEventComponent> EventComponent;

	/** Board / drive / leave boats (server authoritative) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boats", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBoatRiderComponent> BoatRiderComponent;

	/** First-person bending rod (owner only), attached to the first-person camera. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Visuals", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URodBendComponent> FirstPersonRodBend;

	/** Third-person bending rod (others only), attached to GetMesh() HandGrip_R. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Visuals", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URodBendComponent> ThirdPersonRodBend;

	/** Local splash / bite marker / banner helpers. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Visuals", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCatchEffectsComponent> CatchEffects;

	/** Angler cap on third-person head (owner does not see). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Visuals", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> CapMesh;

	/** Local fishing line from rod tip to lure. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Visuals", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UFishingLineComponent> FishingLineComponent;

	/** Local underwater PiP capture (owner only; no replication). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Visuals", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UUnderwaterViewComponent> UnderwaterView;

protected:

	/** Cast Input Action (hold to charge, release to cast) */
	UPROPERTY(EditAnywhere, Category ="Input")
	TObjectPtr<UInputAction> CastAction;

	/** Reel In Input Action (hold while fighting) */
	UPROPERTY(EditAnywhere, Category ="Input")
	TObjectPtr<UInputAction> ReelAction;

	/**
	 * Pay out line during a modern fight (RMB / LT).
	 * Empty skips binding; editor assigns IA_LineOut.
	 */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> LineOutAction;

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

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;

	/** Shared footstep / view-bob step length (cm). Half bob cycle = one step. */
	static constexpr float WalkStepLengthCm = 150.f;

	/** Autotest: force sprint held without pressing Shift/L3. */
	void SetSprintHeldForTest(bool bHeld);

	bool IsSprintHeld() const { return bSprintHeld; }

	/** Handles aim inputs from either controls or UI interfaces (also used by autotest bots). */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoAim(float Yaw, float Pitch);

	/** Handles move inputs from either controls or UI interfaces (also used by autotest bots). */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles jump start inputs from either controls or UI interfaces. */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** Handles jump end inputs from either controls or UI interfaces. */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

	/** Relative attach transform for the first-person rod vs camera (tune in BP). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	FVector RodFPLocation = FVector(55.f, 24.f, -30.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	FRotator RodFPRotation = FRotator(18.f, -6.f, 0.f);

	/** Relative attach transform for the third-person rod (tune in BP). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	FVector RodTPLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	FRotator RodTPRotation = FRotator(20.f, 0.f, 0.f);

	/** Relative attach transform for the cap on the head socket (tune in BP). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	FVector CapLocation = FVector(0.f, 0.f, 8.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	FRotator CapRotation = FRotator(0.f, 90.f, 0.f);

protected:

	/** Loads SM_Angler_Cap at runtime (safe no-op if missing). Rods load in URodBendComponent. */
	void LoadVisualMeshes();

	/** Applies EditAnywhere relative transforms to rod/cap attachments. */
	void ApplyVisualAttachTransforms();

	/** Called from Input Actions for movement input */
	void MoveInput(const FInputActionValue& Value);

	/** Called from Input Actions for looking input */
	void LookInput(const FInputActionValue& Value);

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
	void OnLineOutStarted();
	void OnLineOutCompleted();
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

	URodBendComponent* GetFirstPersonRodBend() const { return FirstPersonRodBend; }
	URodBendComponent* GetThirdPersonRodBend() const { return ThirdPersonRodBend; }
	UCatchEffectsComponent* GetCatchEffects() const { return CatchEffects; }
	UStaticMeshComponent* GetCapMesh() const { return CapMesh; }
	UFishingLineComponent* GetFishingLineComponent() const { return FishingLineComponent; }
	UFishingComponent* GetFishingComponent() const { return FishingComponent; }
	UUnderwaterViewComponent* GetUnderwaterView() const { return UnderwaterView; }

	/** Active rod tip for the local viewer (FP if locally controlled, else TP). */
	FVector GetActiveRodTipWorldLocation() const;

	/**
	 * Hide first-person rod and hands while the Tab menu is open so the menu is not drawn under gear.
	 * Template FirstPersonMesh arms stay render-hidden always; third-person rod stays visible to others.
	 */
	void SetFishingVisualsHiddenForMenu(bool bHideVisuals);

	/** Client: short tournament reward HUD line (winner / participation). */
	UFUNCTION(Client, Reliable)
	void Client_NotifyTournamentReward(ETournamentRewardKind Kind);

	/** True while the Esc pause card is open (does not pause simulation). */
	bool IsPauseCardOpen() const { return PauseCard != nullptr; }

	/** True when Tab inventory or pause card is open (blocks gameplay input / PiP). */
	bool IsInventoryMenuOpen() const;

	void OpenPauseCard();
	void ClosePauseCard();

	/**
	 * Advance walk bob + landing dip (local owner). Safe to call from CatchEffects
	 * so camera FX can stack on the same frame.
	 */
	void UpdateCameraWalkFeel(float DeltaSeconds);

	/** Cosmetic camera offsets (cm / degrees) relative to the FP camera base. Autotest. */
	FVector GetCameraWalkFeelLocationOffset() const { return CameraWalkBobLoc + FVector(0.f, 0.f, -LandingDipCm); }
	FRotator GetCameraWalkFeelRotationOffset() const { return CameraWalkBobRot; }

	/** Current bob envelope 0..1 after stop ease (autotest). */
	float GetCameraWalkBobAmount() const { return WalkBobAmount; }

	/** Authority: force void/underwater teleport (playbot / softlock recovery). Returns true if teleported. */
	bool TryRecoverFromVoidOrUnderwater();

private:

	/** Re-apply angler walk speeds (BP may override C++ constructor defaults). */
	void ApplyAnglerMovementDefaults();

	/** Apply walk vs sprint MaxWalkSpeed + sprint FOV (local). */
	void UpdateSprintMovement(float DeltaSeconds);

	/** Authority: remember grounded shore/dock spots; teleport back if void/underwater. */
	void UpdateSafeGroundAndRecover();

	/** True when Loc is a durable shore/dock stand (Z band, walkable, depth, support). */
	bool IsValidSafeGroundLocation(const FVector& Loc, float WaterZ, FHitResult* OutFloorHit = nullptr) const;

	/** PlayerStart, else nearest dock disembark, else water+120 at Loc XY. */
	FVector ResolveFallbackRecoverLocation(const FVector& HintLoc, float WaterZ) const;

	/** Soft push when wading deeper than MaxWadeDepthCm (no swimming). */
	void ApplyDeepWaterWadeLimit(float WaterZ);

	/** Focus/app deactivate: cancel stuck Charging. */
	void HandleAppDeactivate();

	void OnSprintPressed();
	void OnSprintReleased();

	UPROPERTY()
	TObjectPtr<UMainMenuWidget> PauseCard;

	/** FP camera attach base (matches constructor; CatchEffects stacks on top). */
	FVector CameraBaseRelativeLocation = FVector(-2.8f, 5.89f, 0.0f);
	FRotator CameraBaseRelativeRotation = FRotator(0.0f, 90.0f, -90.0f);

	float WalkBobPhase = 0.f;
	float WalkBobAmount = 0.f;
	FVector CameraWalkBobLoc = FVector::ZeroVector;
	FRotator CameraWalkBobRot = FRotator::ZeroRotator;

	/** Positive cm; applied as negative Z so the camera dips on land. */
	float LandingDipCm = 0.f;
	float LandingDipTime = 0.f;
	float LandingDipDuration = 0.25f;
	float LandingDipStartCm = 0.f;

	/** Last vertical velocity while falling (Landed often clears Z). */
	float LastFallingVelocityZ = 0.f;

	/** Prevents double-advance when CatchEffects + Tick both call Update. */
	uint64 LastWalkFeelFrame = 0;

	bool bSprintHeld = false;
	float WalkSpeedCms = 520.f;
	float SprintSpeedCms = 820.f;
	float CameraFovBase = 70.f;
	float SprintFovOffset = 0.f;
	/** Last MoveInput stick (X=strafe, Y=forward). Used to gate sprint to forward/strafe. */
	FVector2D LastMoveInput2D = FVector2D::ZeroVector;

	/** Authority: last grounded location above water (void/underwater recovery). */
	FVector LastSafeGroundLocation = FVector::ZeroVector;
	bool bHasLastSafeGround = false;
	float VoidRecoverCooldownLeft = 0.f;
	/** Consecutive void/underwater teleports; ≥3 forces PlayerStart. */
	int32 ConsecutiveVoidRecoveries = 0;
	/** One-shot diagnostics for safe-ground floor HitResult / rejection. */
	bool bLoggedSafeGroundFloor = false;
	bool bLoggedRejectedSafeGround = false;

	/** Max water depth (cm) for walking; deeper → soft push back. */
	static constexpr float MaxWadeDepthCm = 100.f;
	/** Capsule Z must sit in [WaterZ-40, WaterZ+SafeGroundMaxAboveWaterCm]. */
	static constexpr float SafeGroundMaxAboveWaterCm = 600.f;
	static constexpr float SafeGroundSupportTraceCm = 2000.f;

	FDelegateHandle AppDeactivateHandle;

};
