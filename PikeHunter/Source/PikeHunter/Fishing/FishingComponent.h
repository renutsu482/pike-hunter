// Pike Hunter - server-authoritative fishing component (cast, bite, fight, catch).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Equipment/EquipmentTypes.h"
#include "Fishing/FishingFight.h"
#include "Fishing/FishingTypes.h"
#include "TimerManager.h"
#include "FishingComponent.generated.h"

class AFishApproachVisual;
class AFishJumpActor;
class AFishVisual;
class ALure;
class UCatchEffectsComponent;
class UCatchScreenWidget;
class UFishData;
class UFishSpeciesCatalog;
class UFishingHUDWidget;
class UFishingRodData;
class UHierarchicalInstancedStaticMeshComponent;
class UInventoryComponent;
class UPlayerProfileComponent;
class URodBendComponent;
enum class EActivityRating : uint8;

/**
 * Handles the fishing loop. Input calls the local API, which sends parameterless RPCs.
 * Charge power, bite timing and fight physics are computed on the server only.
 */
UCLASS(ClassGroup=(Fishing), meta=(BlueprintSpawnableComponent))
class UFishingComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UFishingComponent();

	/** Rod settings. Set on the Blueprint or the component in the editor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fishing")
	TObjectPtr<UFishingRodData> RodData;

	/** Fish fight settings. Empty uses UFishData CDO defaults (no asset required). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fishing")
	TObjectPtr<UFishData> FishData;

	/** Local API: begin charging a cast (call on input pressed). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void StartCharge();

	/** Local API: release the cast (call on input released). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void ReleaseCast();

	/**
	 * Local API: cancel an in-progress charge (menu open, focus loss, timeout).
	 * No-op unless State == Charging.
	 */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void CancelCharge();

	/** Local API: reel pressed (hold while fighting, or collect / set hook otherwise). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void ReelPressed();

	/** Local API: reel released (stops reeling during a fight). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void ReelReleased();

	/** Local API: pay out line (modern fight; hold RMB / LT). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void LineOutPressed();

	/** Local API: stop paying out line. */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void LineOutReleased();

	/** Local API: lateral pressure −1..1 during modern fight (A/D / stick X). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void SetSidePressure(float Axis);

	/** Local API: raise drag one step (legacy fight; ignored while modern Fighting). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void DragUp();

	/** Local API: lower drag one step (legacy fight; ignored while modern Fighting). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void DragDown();

	/** Cast charge power 0..1 (HUD). Valid while Charging. */
	UFUNCTION(BlueprintPure, Category="Fishing")
	float GetCastPower01() const;

	/** Local API: sell the landed fish (CatchScreen only). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void SellFish();

	/** Local API: put the landed fish in the trophy room (CatchScreen only). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void TrophyFish();

	/** Local API: release the landed fish (CatchScreen only). */
	UFUNCTION(BlueprintCallable, Category="Fishing")
	void ReleaseFish();

	UFUNCTION(BlueprintPure, Category="Fishing")
	EFishingState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category="Fishing")
	ALure* GetActiveLure() const { return ActiveLure; }

	/** Landed catch prop (server-spawned, replicated). */
	UFUNCTION(BlueprintPure, Category="Visuals")
	AFishVisual* GetActiveCaughtFish() const { return ActiveCaughtFish; }

	/** Active bite/fight species id for local visuals (authority; empty on remote clients). */
	UFUNCTION(BlueprintPure, Category="Visuals")
	FName GetVisualSpeciesId() const;

	/** Approximate length for local approach/fight fish (authority). */
	UFUNCTION(BlueprintPure, Category="Visuals")
	float GetVisualLengthCm() const;

	/** Bite-wait timer remaining (authority); -1 when inactive. */
	float GetBiteWaitRemainingSeconds() const;

	/**
	 * True when a cast can start (Idle, and if aboard a boat then |speed| <= 60 cm/s).
	 * Does not mutate state; Server_StartCharge enforces the same rule.
	 */
	UFUNCTION(BlueprintPure, Category="Fishing")
	bool CanStartCast() const;

	/** Lake activity rating for the equipped lure at the current clock/weather (HUD). */
	UFUNCTION(BlueprintPure, Category="Fishing")
	EActivityRating GetCurrentActivityRating() const;

	/** Weighted lake activity (1.0 when activity is disabled or time/weather is missing). */
	UFUNCTION(BlueprintPure, Category="Fishing")
	float GetCurrentLakeActivity() const;

	/** Offshore zone id resolved when the lure entered water (none = shore / locked / no zone). */
	UFUNCTION(BlueprintPure, Category="Fishing")
	FName GetActiveZoneId() const { return ActiveZoneId; }

	/** Display name for the active offshore zone; empty when none. */
	UFUNCTION(BlueprintPure, Category="Fishing")
	FText GetActiveZoneDisplayName() const;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

#if !UE_BUILD_SHIPPING
	/** Host helpers for pike.net.autotest mode 2 (authority only). */
	void NetTest_EnsureLureInWater();
	void NetTest_ForceBiteNow();
	void NetTest_ForceLandCatch();
	/** From FishBiting or Fighting: end in CatchScreen. */
	void NetTest_ForceHookAndLand();
	/** From FishBiting: start fight only (no land). */
	void NetTest_ForceStartFight();
	void NetTest_ForceCastIntoWater();
	void NetTest_CancelToIdle();
	/** Fire one cosmetic Multicast_FishJump (authority). */
	void NetTest_ForceFishJump();

	/**
	 * Stage shots: spawn/move lure DistCm ahead of control-forward.
	 * bAir → LureInFlight frozen mid-cast; else float on water (jerkbait visual).
	 */
	void NetTest_StageLureInFront(float DistCm, float HeightCm, bool bAir);

	/** Pin ActiveFishData to Northern Pike for staged catch / jump shots. */
	void NetTest_ForcePikeSpecies();

	/** Hold FightSim still and pin FightTension for staged fight screenshots. */
	void NetTest_SetStageFightHold(bool bHold, float Tension = 0.85f);

	/** While Charging: rewrite ChargeStartServerTime so ComputeChargeAlpha ≈ Alpha01. */
	void NetTest_ForceChargeAlpha(float Alpha01);

	/** Local fight / catch widgets (null on remote pawns / -nullrhi). */
	UFishingHUDWidget* GetFightHUDWidget() const { return FightHUD; }
	UCatchScreenWidget* GetCatchScreenWidget() const { return CatchHUD; }

	/** When true, Tick skips FightSim.Step (stage screenshot freeze). */
	bool bStageShotFreezeFight = false;
#endif

	/** Current fight line distance in cm (authority / local sim). */
	float GetFightDistanceCm() const { return FightSim.DistanceCm; }

	/** Modern fight lateral pressure −1..1 (local/authority). */
	float GetSidePressureAxis() const { return SidePressureAxis; }

	/** Replicated fight readouts for HUD / clients (no OnRep). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	float FightTension = 0.f;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	float FightStamina = 1.f;

	/** Distance / MaxLineLengthCm (0 = at feet, 1 = max line). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	float FightDistanceAlpha = 0.f;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	float DragSetting = 0.4f;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	EFishPhase FightPhase = EFishPhase::Resting;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	bool bReelHeld = false;

	/** Modern fight: paying out line. */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	bool bLineOutHeld = false;

	/** Modern fight: fish run direction ±1 for HUD arrow. */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	float FightFishSide = 1.f;

	/** Modern fight: tension is inside the safe stamina band. */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	bool bFightInSafeZone = false;

	/** Modern fight: near auto-drag / break warning. */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	bool bFightWarning = false;

	/** Modern fight: seconds of continuous slack (FishLost at 4.0). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	float FightSlackSeconds = 0.f;

	/** True when the active fight uses modern physics (live play / mode 51). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	bool bFightModern = true;

	/** Why the last LineBroken / FishLost ended (HUD banner). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	ELossReason LastLossReason = ELossReason::LineSnapped;

	/** Localized fight-loss banner (set on FinishFight; empty when not showing a loss). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fight")
	FText LastFightResultBanner;

	/** Last landed fish (shown on catch screen). */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Catch")
	FCaughtFish LastCatch;

	/**
	 * Offshore zone id for the current lure (set on enter water from a boat; cleared with the lure).
	 * Replicated for the profile HUD zone line.
	 */
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fishing")
	FName ActiveZoneId = NAME_None;

	/**
	 * Quantized rod tension for remote viewers (0..255). Narrow-band; server writes on change.
	 * Owner uses FightTension directly for FirstPersonRodBend.
	 */
	UPROPERTY(ReplicatedUsing=OnRep_RodBendQuantized, VisibleAnywhere, BlueprintReadOnly, Category="Visuals")
	uint8 RodBendQuantized = 0;

	/** Local cosmetic helpers (splash pool, banner, camera). */
	UCatchEffectsComponent* ResolveCatchEffects() const;

	URodBendComponent* ResolveLocalRodBend() const;
	URodBendComponent* ResolveRemoteRodBend() const;

#if !UE_BUILD_SHIPPING
	/** Mode 53 / net: force Multicast_FishJump on a short interval. */
	bool bAutoTestForceFishJumps = false;
	int32 AutoTestFishJumpCount = 0;

	/** Mode 54: force ScheduleBite wait to 2 seconds. */
	bool bAutoTestShortBiteWait = false;
#endif

protected:

	UFUNCTION(Server, Reliable)
	void Server_StartCharge();

	UFUNCTION(Server, Reliable)
	void Server_ReleaseCast();

	UFUNCTION(Server, Reliable)
	void Server_CancelCharge();

	UFUNCTION(Server, Reliable)
	void Server_ReelHold();

	UFUNCTION(Server, Reliable)
	void Server_ReelRelease();

	UFUNCTION(Server, Reliable)
	void Server_LineOutHold();

	UFUNCTION(Server, Reliable)
	void Server_LineOutRelease();

	UFUNCTION(Server, Reliable)
	void Server_SetSidePressure(float Axis);

	UFUNCTION(Server, Reliable)
	void Server_DragUp();

	UFUNCTION(Server, Reliable)
	void Server_DragDown();

	UFUNCTION(Server, Reliable)
	void Server_SellFish();

	UFUNCTION(Server, Reliable)
	void Server_TrophyFish();

	UFUNCTION(Server, Reliable)
	void Server_ReleaseFish();

	UFUNCTION()
	void OnRep_State();

	UFUNCTION()
	void OnRep_RodBendQuantized();

	/** Cosmetic: fish jump (all clients). */
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_FishJump(FVector WaterLocation, FName SpeciesId, float LengthCm, float YawDeg);

	/** Cosmetic: bite / hook / land / loss FX (all clients). */
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_CatchActionFx(ECatchActionFx Kind, FVector WaterLocation);

	/** Local: apply rod bend from sim / quantized value. */
	void UpdateRodBendVisuals(float DeltaTime);

	/** Local cosmetic: reel spool/crank spin for FP/TP rod visuals. */
	void UpdateReelSpinVisuals(float DeltaTime);

	/** Local cosmetic: cast charge pose + release whip / tip blend. */
	void UpdateCastPoseVisuals();

	/** Server: schedule / fire cosmetic fish jumps during fight. */
	void UpdateFishJumpTimer(float DeltaTime);

	/** Local: play catch / loss banner from current state. */
	void PresentCatchOrLossBanner();

	/** Bound to ALure::OnLureLanded on the server. */
	UFUNCTION()
	void HandleLureLanded();

	/** Bound to ALure::OnLureEnteredWater on the server. */
	UFUNCTION()
	void HandleLureEnteredWater();

	/** Server only. Called when the flight time limit runs out. */
	void HandleFlightTimeExpired();

	/** Server only. Schedules a random bite wait after the lure is in water. */
	void ScheduleBite();

	/** Server only. Starts the bite reaction window. */
	void HandleBiteStart();

	/** Server only. Player missed the bite window; fish escapes. */
	void HandleBiteWindowExpired();

	/** Server only. Starts the fight sim after a successful hook set. */
	void StartFight();

	/** Server only. Applies a finished fight result (CatchScreen, LineBroken, or FishLost). */
	void FinishFight(EFishingState EndState, bool bLostToSlack, ELossReason LossReason = ELossReason::LineSnapped);

	/** Server only. Builds LastCatch from SizeAlpha and fight duration. */
	void BuildLastCatch(float FightSeconds);

	/** Server only. Clears LineBroken/FishLost back to Idle. */
	void HandleEndStateExpired();

	/** Server only. Cancels the flight time limit timer. */
	void ClearFlightTimer();

	/** Server only. Cancels bite wait and bite window timers. */
	void ClearBiteTimers();

	/** Server only. Cancels the post-fight display timer. */
	void ClearEndStateTimer();

	/** Current server world time in seconds (0 if there is no game state yet). */
	double GetServerNow() const;

	/**
	 * Active bite/fight species when set; else manual FishData; else pike CDO.
	 * Cleared when returning to Idle after a decision or failed fight display.
	 */
	const UFishData* ResolveFishData() const;

	/** Server: pick species for the current bite (catalog + lure attraction). */
	const UFishData* SelectSpeciesForBite();

	/**
	 * Sample lure spot quality: water depth under the lure and nearest shore distance.
	 * Returns false if there is no world / lure. Out values are centimeters.
	 */
	bool SampleLureSpotQuality(float& OutDepthCm, float& OutShoreDistanceCm) const;

	/**
	 * Weighted pick helper (shared by bite selection and autotests).
	 * When Lake is non-null, multiplies each weight by the lake table entry (missing = 0).
	 * When bApplyActivity is true, also multiplies by FFishActivity::ComputeSpeciesActivity.
	 * When Zone is non-null, multiplies by GetZoneSpeciesMultiplier (missing = 1).
	 * When MaxAvgLengthCm > 0, species with (Min+Max)/2 above that get weight 0.
	 * All-zero weights → first catalog species (never crashes).
	 */
	static const UFishData* PickWeightedSpecies(
		const UFishSpeciesCatalog& Catalog,
		const TMap<FName, float>& Attraction,
		FRandomStream& Rng,
		const struct FLakeDef* Lake = nullptr,
		bool bApplyActivity = false,
		float Hours = 12.f,
		FName WeatherId = NAME_None,
		const struct FOffshoreZone* Zone = nullptr,
		float MaxAvgLengthCm = 0.f);

	/** Attraction for SpeciesId; missing key = 1.0. */
	static float GetSpeciesAttraction(const TMap<FName, float>& Attraction, FName SpeciesId);

	/**
	 * True when bite wait / species selection should use time+weather activity.
	 * Autotest modes keep activity off except 26 and 27.
	 */
	bool IsActivityEnabled() const;

	/**
	 * True when offshore zone multipliers / size bias apply.
	 * Autotest keeps zones off except mode 44.
	 */
	bool IsOffshoreZoneEffectEnabled() const;

	/**
	 * True when FightTooShort / CatchTooSoon / RateLimited apply.
	 * Off during fishing/net autotest unless mode 46 sets the enforce flag.
	 */
	bool ShouldEnforceCatchTimingRules() const;

	/**
	 * Server: resolve ActiveZoneId from boat + lure XY (clears when shore / locked / no zone).
	 * Snapshot at lure-enter-water; cleared when the lure is destroyed.
	 */
	void ResolveActiveOffshoreZone();

	/** Look up ActiveZoneId in the current lake; nullptr if none. */
	const struct FOffshoreZone* GetActiveOffshoreZoneDef() const;

	/**
	 * True when live fights apply species BiteOffRiskPerSec.
	 * Autotest modes keep bite-off off except mode 31 (pure sim sets risk itself).
	 */
	bool IsBiteOffEnabled() const;

	/** Bite-wait multiplier from current lake activity (1.0 if disabled / no clock). */
	float GetActivityBiteWaitMultiplier() const;

	/** Resolve clock + weather for activity; returns false when actor is missing. */
	bool TryGetActivityClock(float& OutHours, FName& OutWeatherId) const;

	/** Owner's profile component, if any. */
	UPlayerProfileComponent* ResolveProfile() const;

	/** Owner's inventory component, if any. */
	UInventoryComponent* ResolveInventory() const;

	/** Equipped loadout stats, or neutral if inventory is missing. */
	FEffectiveTackle GetActiveEffectiveTackle() const;

	/** Build fight params from rod + effective equipment (server snapshot). */
	static FFightTackle MakeFightTackle(const UFishingRodData& Rod, const FEffectiveTackle& Eff);

	/** After a catch decision: clear fight readouts and return to Idle. */
	void ReturnToIdleAfterDecision();

	/** Server: push verified LastCatch onto the leaderboard (Sell/Trophy/Release). */
	void SubmitLastCatchToLeaderboard();

	/** Server: spawn AFishVisual in front of the owner from LastCatch. */
	void SpawnCaughtFishVisual();

	/**
	 * Server: remove the catch prop.
	 * bAnimateRelease slides it toward water then destroys; otherwise Destroy now.
	 */
	void DestroyCaughtFishVisual(bool bAnimateRelease);

	/** Server: apply equipped lure id to a newly spawned ALure. */
	void ApplyLureVisualId(ALure* Lure) const;

	/** Charge power in [0,1] based on server time. Needs valid RodData. */
	float ComputeChargeAlpha() const;

	/** Server only. Destroys the active lure, if any. */
	void DestroyActiveLure();

	/** Display name for a rarity enum value (for logs / UI). */
	static FString RarityToString(EFishRarity Rarity);

#if !UE_BUILD_SHIPPING
	/** Auto-test: release the cast after a full charge. */
	void AutoTest_ReleaseCast();

	/** Auto-test: reel during the bite window to set the hook. */
	void AutoTest_Hook();

	/** Auto-test: Sell / Trophy / Release after CatchScreen (modes 3 / 7 / 6). */
	void AutoTest_DecideCatch();

	/** Auto-test bot decisions while Fighting (modes 3/4/5/6/7). */
	void AutoTest_UpdateFightBot(float DeltaTime);

	/** Auto-test mode 51: modern fight balance (pure sim + live SmartBot). */
	void AutoTest_RunModernFight();

	/** Auto-test mode 8: price/XP math, level-ups, trophy capacity. */
	void AutoTest_RunEconomy();

	/** Auto-test mode 9: save then load in-process (writes AutoTest_Profile). */
	void AutoTest_RunSaveLoad();

	/** Auto-test mode 10: load AutoTest_Profile left by mode 9 (separate process). */
	void AutoTest_RunPersist();

	/** Auto-test mode 11: catalog, grant/equip, migration v1→v2, leave AutoTest_Profile. */
	void AutoTest_RunInventory();

	/** Auto-test mode 12: load inventory left by mode 11 (separate process). */
	void AutoTest_RunInventoryPersist();

	/** Auto-test mode 13: economy pacing simulation (no fight). */
	void AutoTest_RunPacing();

	/** Auto-test mode 14: shop purchase validation (leaves AutoTest_Profile). */
	void AutoTest_RunShop();

	/** Auto-test mode 15: shop persistence from mode 14 (separate process). */
	void AutoTest_RunShopPersist();

	/** Auto-test mode 16: pure fight sim across starter/mid/pro loadouts. */
	void AutoTest_RunTackleSim();

	/** Auto-test mode 17: equip mid gear, cast once, verify live multipliers. */
	void AutoTest_PrepareTackleLive();

	/** Auto-test mode 20: lure species mix + per-species profile stats. */
	void AutoTest_RunSpecies();

	/** Auto-test mode 21: load species stats left by mode 20 (separate process). */
	void AutoTest_RunSpeciesPersist();

	/** Auto-test mode 22: lake catalog, filter, travel validate, Map menu, LastLakeId (leaves slot). */
	void AutoTest_RunLake();

	/** Auto-test mode 23: load LastLakeId left by mode 22 (separate process). */
	void AutoTest_RunLakePersist();

	/** Auto-test mode 24: time/weather math, catalog, runtime actor (no fight). */
	void AutoTest_RunWeather();

	/** Auto-test mode 25: time/weather replication flags + soft clock correct (no fight). */
	void AutoTest_RunWeatherNet();

	/** Auto-test mode 26: pure activity math + species mix under activity (no fight). */
	void AutoTest_RunActivity();

	/** Auto-test mode 27: live ScheduleBite wait mult + HUD rating under activity (no fight). */
	void AutoTest_RunActivityLive();

	/** Auto-test mode 28: carp/catfish catalog, lake tables, natural baits, save (no fight). */
	void AutoTest_RunSpecies5();

	/** Auto-test mode 29: pure fight sim for carp and catfish vs starter/pro tackle. */
	void AutoTest_RunSpecies5FightSim();

	/** Auto-test mode 30: live SelectSpeciesForBite with boilie vs spoon (no fight). */
	void AutoTest_RunSpecies5Live();

	/** Auto-test mode 31: pure fight sim bite-off rates by leader / species. */
	void AutoTest_RunBiteOffSim();

	/** Auto-test mode 32: leader catalog, MergeStats, shop, v4 migration (leaves steel equipped). */
	void AutoTest_RunLeader();

	/** Auto-test mode 33: load leader loadout left by mode 32 (separate process). */
	void AutoTest_RunLeaderPersist();

	/** Auto-test mode 40: boat catalog, shop, v6/v4 migration (leaves boat_motor equipped). */
	void AutoTest_RunBoat();

	/** Auto-test mode 41: load boat loadout left by mode 40 (separate process). */
	void AutoTest_RunBoatPersist();

	/** Auto-test mode 42: pure FBoatSim checks (no map actors required). */
	void AutoTest_RunBoatSim();

	/** Auto-test mode 43: live dock / board / drive / cast / travel Busy on Lvl_Lake01. */
	void AutoTest_RunBoatLive();

	/** Auto-test mode 44: offshore zones on Lvl_Lake03 only (SKIP on other maps). */
	void AutoTest_RunOffshoreZone();

	/** Auto-test mode 45: rod/line/lure/fish/cap visuals (Lvl_Lake01). */
	void AutoTest_RunVisuals();

	/** Auto-test mode 53: catch action + bending rod (Lvl_Lake01). */
	void AutoTest_RunCatchAction();

	/** Auto-test mode 54: real PlayerController InputKey cast/hook/fight/sell/escape. */
	void AutoTest_TickRealInput(float DeltaTime);

	/** Auto-test mode 55: UI kit (scale, icons, bars, keycaps, fight HUD visibility). */
	void AutoTest_RunUIKit();

	/** Auto-test mode 56: catch card state machine, rewards, unlocks, toast queue. */
	void AutoTest_RunCatchCard();

	/** Auto-test mode 57: redesigned Tab menu open/pages/categories/badges/stat compare. */
	void AutoTest_RunMenuUI();

	/** Auto-test mode 58: FP gloved hands, hidden Manny arms, view bob (Lvl_Lake01). */
	void AutoTest_RunHands();

	/** Auto-test mode 59: audio subsystem counters / loops / ambience / boat (Lvl_Lake01). */
	void AutoTest_TickAudio(float DeltaTime);

	/** Auto-test mode 61: underwater PiP, approach phases, capture limits (Lvl_Lake01). */
	void AutoTest_RunUnderwater();

	/** Auto-test mode 62: cast pose backswing / whip on FP+TP rods (Lvl_Lake01). */
	void AutoTest_TickCastPose(float DeltaTime);

	/** Auto-test mode 63: cast sweep grid (power×yaw×pitch) — no hung lures, range band. */
	void AutoTest_TickCastSweep(float DeltaTime);

	/** Auto-test mode 64: calm wave-only ambience (near/far water, no legacy loops, volume caps). */
	void AutoTest_TickCalmAudio(float DeltaTime);

	/** Auto-test mode 65: reel crank/spool mesh + spin + idle settle. */
	void AutoTest_TickReelCrank(float DeltaTime);
	void AutoTest_TickShoreBite(float DeltaTime);

	/** Auto-test mode 66: walk accel/brake, view bob, landing dip (Lvl_Lake01). */
	void AutoTest_TickWalkFeel(float DeltaTime);

	/** Auto-test mode 67: approach/inspect/strike/leave + fight darts + jump duration. */
	void AutoTest_TickFishBehavior(float DeltaTime);

	/** Auto-test mode 68: graphics settings round-trip + settings widget build. */
	void AutoTest_RunGraphics();

	/** Auto-test mode 69: English/Turkish localization + GameUserSettings culture. */
	void AutoTest_RunLocalization();

	/** Auto-test mode 70: lure water FX — plop / wake / idle ripples / ring cap. */
	void AutoTest_TickLureWater(float DeltaTime);

	/** Auto-test mode 72: boat buy auto-equip + dock board/drive/leave UX. */
	void AutoTest_TickBoatUx(float DeltaTime);

	/** Auto-test mode 73: fishing line does not clip through dock bounds. */
	void AutoTest_TickLineClip(float DeltaTime);

	/** Auto-test mode 74: approach nearest land rock + blocker diagnostics. */
	void AutoTest_TickRockClimb(float DeltaTime);

	/** Auto-test mode 75: seeded random player bot + per-frame invariants (~4 min). */
	void AutoTest_TickPlayBot(float DeltaTime);

	/** Auto-test mode 46: FCatchValidator unit + live BestLength gating (no map fight). */
	void AutoTest_RunValidator();

	/** Auto-test mode 47: leaderboards unit + live sell + Boards menu (AutoTest dir). */
	void AutoTest_RunBoards();

	/** Auto-test mode 48: FTournamentScoring unit (best-3, ties, rewards); no map fight. */
	void AutoTest_RunTournament();

	/** Auto-test mode 49: weekly challenges / seasons / featured sell / save v8 (leaves slot). */
	void AutoTest_RunEvents();

	/** Auto-test mode 50: load event state left by mode 49 (separate process). */
	void AutoTest_RunEventsPersist();

	/** Auto-test mode 52: walk into lake / rocks / pier; lure+boat ignore LakeBarrier (any lake map). */
	void AutoTest_RunWalkCollision();

	/** Auto-test mode 34: quest catalog, daily pick, events, day roll, save v6, Quests menu (leaves slot). */
	void AutoTest_RunQuest();

	/** Auto-test mode 35: load quest state left by mode 34 (separate process). */
	void AutoTest_RunQuestPersist();

	/** Auto-test mode 36: Journal/Trophies pages, SpeciesRecords, trophy sell (no fight). */
	void AutoTest_RunJournal();

	/** Auto-test mode 37: per-lake weather weights + LastLakeId sync (any lake map). */
	void AutoTest_RunLakeWeather();

	/** Auto-test mode 38: Misty Lake (Lvl_Lake02) only; SKIP on wrong/missing map. */
	void AutoTest_RunLake02();

	/** Auto-test mode 39: Deep Lake (Lvl_Lake03) only; SKIP on wrong/missing map. */
	void AutoTest_RunLake03();

	/** True when running any autotest mode (fixed RNG seed). */
	bool IsAutoTestActive() const;
#endif

	/** Whether this cast should use modern fight physics (false for legacy autotests / net). */
	bool ShouldUseModernFight() const;

	/**
	 * Server RPC guard: component owner must be an authority-possessed player pawn.
	 * Unreal already drops cross-owner Server RPCs; this rejects stray direct calls.
	 */
	bool EnsureOwningPlayerAuthority() const;

	/** Push owner actor net update after fishing state changes (snappier client HUD). */
	void MarkFishingNetDirty();

	UPROPERTY(ReplicatedUsing=OnRep_State, VisibleAnywhere, BlueprintReadOnly, Category="Fishing")
	EFishingState State = EFishingState::Idle;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fishing")
	float ChargeStartServerTime = 0.f;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Fishing")
	TObjectPtr<ALure> ActiveLure;

	/** Server-spawned catch prop; not replicated as a pointer (actor itself replicates). */
	UPROPERTY()
	TObjectPtr<AFishVisual> ActiveCaughtFish;

	/** Local fight HUD (created only for locally controlled pawns when rendering). */
	UPROPERTY()
	TObjectPtr<UFishingHUDWidget> FightHUD;

	/** Local catch screen (created only for locally controlled pawns when rendering). */
	UPROPERTY()
	TObjectPtr<UCatchScreenWidget> CatchHUD;

	/** Server only. Active fight simulation. */
	FFishingFightSim FightSim;

	/** Server only. Fight params snapshot for the current cast (equipment applied). */
	FFightTackle ActiveFightTackle;

	/** Server only. Lateral pressure −1..1 for modern fight. */
	float SidePressureAxis = 0.f;

	/** Server only. Size roll for the current hooked fish (0..1). */
	float PendingSizeAlpha = 0.f;

	/** Server only. Species selected at bite start (catalog/CDO; not GC-tracked). */
	const UFishData* ActiveFishData = nullptr;

#if !UE_BUILD_SHIPPING
	/** Server only. Last cast / bite values for live tackle autotest. */
	float AutoTestLastCastSpeed = 0.f;
	float AutoTestLastBiteWait = 0.f;
	float AutoTestLastBiteWindow = 0.f;
	float AutoTestLastCastSpeedMult = 1.f;
	float AutoTestLastBiteWaitMult = 1.f;
	/** Activity wait multiplier from the last ScheduleBite (1.0 when activity off). */
	float AutoTestLastActivityWaitMult = 1.f;
#endif

	/** Server only. World time when the current fight started. */
	double FightStartServerTime = 0.0;

	/** Server only. Fires when the lure has been in the air for too long. */
	FTimerHandle FlightTimerHandle;

	/** Server only. World time when LureInFlight began (Tick backup if timer misses). */
	double FlightStartServerTime = 0.0;

	/** Server only. UWorld::GetTimeSeconds anchors for softlock timeouts. */
	double ChargeStartWorldTime = 0.0;
	double FlightStartWorldTime = 0.0;

	/** Server only. Fires when the random bite wait elapses. */
	FTimerHandle BiteWaitTimerHandle;

	/** Server only. Fires when the player fails to set the hook in time. */
	FTimerHandle BiteWindowTimerHandle;

	/** Server only. Returns to Idle after showing a fight result. */
	FTimerHandle EndStateTimerHandle;

	/** Server only. World time when the current bite started (for reaction-time logging). */
	double BiteStartServerTime = 0.0;

	/** Server only. Cosmetic jump RNG (does not touch fight sim RNG). */
	FRandomStream FishJumpRng;
	float FishJumpCooldownLeft = 0.f;
	EFishingState PrevCosmeticState = EFishingState::Idle;

	/** Local: previous fishing state for cast pose / whip edge detect. */
	EFishingState CastPosePrevState = EFishingState::Idle;

	/** Local: last charge alpha while Charging (used for whip power on release). */
	float LastCastChargeAlpha = 0.f;
	float PrevFightDistanceCmForSpin = 0.f;

	/** Near-shore / shallow cast: prefer small species on the next bite pick. */
	bool bBitePreferSmallSpecies = false;

	/** True after one retrieve stretch was applied to the active bite wait timer. */
	bool bShoreRetrieveStretchApplied = false;

	/** Last sampled lure spot (cm); used by ScheduleBite / SelectSpeciesForBite. */
	float LastLureDepthCm = 0.f;
	float LastLureShoreDistCm = 0.f;

#if !UE_BUILD_SHIPPING
	bool bAutoTestFinished = false;
	bool bAutoTestCastQueued = false;
	bool bAutoTestHookQueued = false;
	bool bAutoTestCatchQueued = false;
	bool bAutoTestEconomyQueued = false;
	bool bAutoTestSaveLoadQueued = false;
	bool bAutoTestInventoryQueued = false;
	bool bAutoTestPacingQueued = false;
	bool bAutoTestShopQueued = false;
	bool bAutoTestTackleQueued = false;
	bool bAutoTestTackleLivePrepared = false;
	bool bAutoTestSpeciesQueued = false;
	bool bAutoTestLakeQueued = false;
	bool bAutoTestWeatherQueued = false;
	bool bAutoTestActivityQueued = false;
	bool bAutoTestSpecies5Queued = false;
	bool bAutoTestLeaderQueued = false;
	bool bAutoTestBoatQueued = false;
	bool bAutoTestBoatSimQueued = false;
	bool bAutoTestBoatLiveQueued = false;
	bool bAutoTestOffshoreZoneQueued = false;
	bool bAutoTestVisualsQueued = false;
	bool bAutoTestValidatorQueued = false;
	bool bAutoTestBoardsQueued = false;
	bool bAutoTestTournamentQueued = false;
	bool bAutoTestEventsQueued = false;
	bool bAutoTestWalkCollisionQueued = false;
	bool bAutoTestCatchActionQueued = false;
	bool bAutoTestRealInputQueued = false;
	bool bAutoTestUIKitQueued = false;
	bool bAutoTestCatchCardQueued = false;
	bool bAutoTestMenuUIQueued = false;
	bool bAutoTestHandsQueued = false;
	bool bAutoTestAudioQueued = false;
	bool bAutoTestUnderwaterQueued = false;
	bool bAutoTestCastPoseQueued = false;
	int32 AutoTestCastPosePhase = 0;
	double AutoTestCastPosePhaseStart = 0.0;
	bool bAutoTestCastSweepQueued = false;
	int32 AutoTestCastSweepPhase = 0;
	int32 AutoTestCastSweepIndex = 0;
	double AutoTestCastSweepPhaseStart = 0.0;
	FVector AutoTestCastSweepOrigin = FVector::ZeroVector;
	int32 AutoTestCastSweepWater = 0;
	int32 AutoTestCastSweepGround = 0;
	int32 AutoTestCastSweepHung = 0;
	int32 AutoTestCastSweepTimeout = 0;
	float AutoTestCastSweepMinDistM = 1.e9f;
	float AutoTestCastSweepMaxDistM = 0.f;
	float AutoTestCastSweepFullPowerMinM = 1.e9f;
	float AutoTestCastSweepFullPowerMaxM = 0.f;
	float AutoTestCastSweepMinPowerMinM = 1.e9f;
	float AutoTestCastSweepMinPowerMaxM = 0.f;
	FString AutoTestCastSweepLastStop;
	bool bAutoTestCalmAudioQueued = false;
	int32 AutoTestCalmAudioPhase = 0;
	double AutoTestCalmAudioPhaseStart = 0.0;
	FVector AutoTestCalmAudioNearLoc = FVector::ZeroVector;
	FVector AutoTestCalmAudioFarLoc = FVector::ZeroVector;
	uint32 AutoTestCalmAudioWaveNear = 0;
	bool bAutoTestReelCrankQueued = false;
	int32 AutoTestReelCrankPhase = 0;
	double AutoTestReelCrankPhaseStart = 0.0;
	float AutoTestReelCrankAngleStart = 0.f;
	float AutoTestReelCrankAngleLast = 0.f;
	float AutoTestReelCrankSpoolStart = 0.f;
	float AutoTestReelCrankHandleStart = 0.f;
	bool bAutoTestWalkFeelQueued = false;
	int32 AutoTestWalkFeelPhase = 0;
	double AutoTestWalkFeelPhaseStart = 0.0;
	float AutoTestWalkFeelBobPeak = 0.f;
	float AutoTestWalkFeelLandingMinZ = 0.f;
	bool bAutoTestWalkFeelAccelChecked = false;
	bool bAutoTestWalkFeelBrakeChecked = false;
	bool bAutoTestWalkFeelSprintChecked = false;
	bool bAutoTestShoreBiteQueued = false;
	int32 AutoTestShoreBitePhase = 0;
	double AutoTestShoreBitePhaseStart = 0.0;
	/** <0 = sample real world; >=0 overrides SampleLureSpotQuality in ScheduleBite. */
	float AutoTestForceDepthCm = -1.f;
	float AutoTestForceShoreDistCm = -1.f;
	bool bAutoTestBiteWasScheduled = false;
	float AutoTestLastScheduledBiteWait = 0.f;
	bool bAutoTestFishBehaviorQueued = false;
	bool bAutoTestGraphicsQueued = false;
	bool bAutoTestLocalizationQueued = false;
	bool bAutoTestLureWaterQueued = false;
	int32 AutoTestLureWaterPhase = 0;
	double AutoTestLureWaterPhaseStart = 0.0;
	int32 AutoTestLureWaterSplashAtPlop = 0;
	int32 AutoTestLureWaterRippleAtIdleStart = 0;
	int32 AutoTestLureWaterWakeAtReelStart = 0;
	float AutoTestLureWaterPeakRings = 0.f;
	FVector AutoTestLureWaterMoveDir = FVector::ForwardVector;
	bool bAutoTestBoatUxQueued = false;
	int32 AutoTestBoatUxPhase = 0;
	double AutoTestBoatUxPhaseStart = 0.0;
	FVector AutoTestBoatUxStartBoatLoc = FVector::ZeroVector;
	float AutoTestBoatUxStartYaw = 0.f;
	bool bAutoTestLineClipQueued = false;
	int32 AutoTestLineClipPhase = 0;
	double AutoTestLineClipPhaseStart = 0.0;
	bool bAutoTestRockClimbQueued = false;
	int32 AutoTestRockClimbPhase = 0;
	double AutoTestRockClimbPhaseStart = 0.0;
	FVector AutoTestRockClimbTarget = FVector::ZeroVector;
	FVector AutoTestRockClimbStart = FVector::ZeroVector;
	FBox AutoTestRockClimbBox = FBox(ForceInit);
	TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent> AutoTestRockClimbHism;
	int32 AutoTestRockClimbInstance = INDEX_NONE;
	FVector AutoTestRockClimbApproachDir = FVector::ForwardVector;
	float AutoTestRockClimbMinGap = TNumericLimits<float>::Max();
	float AutoTestRockClimbClosestApproach = TNumericLimits<float>::Max();
	float AutoTestRockClimbStuckSeconds = 0.f;
	bool bAutoTestRockClimbOnTop = false;
	bool bAutoTestRockClimbPassedFarSide = false;
	bool bAutoTestRockClimbBlockerLogged = false;
	double AutoTestRockClimbNextJumpAt = 0.0;

	bool bAutoTestPlayBotQueued = false;
	double AutoTestPlayBotStartTime = 0.0;
	double AutoTestPlayBotNextActionAt = 0.0;
	FRandomStream AutoTestPlayBotRng;
	EFishingState AutoTestPlayBotLastState = EFishingState::Idle;
	double AutoTestPlayBotStateEnterTime = 0.0;
	bool bAutoTestPlayBotCastHeld = false;
	bool bAutoTestPlayBotReelHeld = false;
	bool bAutoTestPlayBotLineOutHeld = false;
	bool bAutoTestPlayBotSprintHeld = false;
	FVector2D AutoTestPlayBotMoveAxis = FVector2D::ZeroVector;
	FString AutoTestPlayBotHudText;
	double AutoTestPlayBotHudTextSince = 0.0;
	int32 AutoTestPlayBotViolationTotal = 0;
	TMap<FName, int32> AutoTestPlayBotViolationCounts;
	TMap<FName, TArray<FString>> AutoTestPlayBotViolationSamples;
	TMap<FName, double> AutoTestPlayBotViolationLastAt;
	FVector AutoTestPlayBotLakeCenter = FVector::ZeroVector;
	float AutoTestPlayBotLakeRadius = 20000.f;
	float AutoTestPlayBotWaterZ = 0.f;
	int32 AutoTestFishBehaviorPhase = 0;
	double AutoTestFishBehaviorPhaseStart = 0.0;
	TWeakObjectPtr<AFishApproachVisual> AutoTestFishBehaviorApproach;
	TWeakObjectPtr<AFishJumpActor> AutoTestFishBehaviorJump;
	int32 AutoTestFishBehaviorLastPhaseIdx = 0;
	int32 AutoTestFishBehaviorPhaseFlags = 0;
	FVector AutoTestFishBehaviorLure = FVector::ZeroVector;
	FVector AutoTestFishBehaviorFightMin = FVector::ZeroVector;
	FVector AutoTestFishBehaviorFightMax = FVector::ZeroVector;
	float AutoTestFishBehaviorFightMaxDist = 0.f;
	bool bAutoTestModernFightQueued = false;
	/** Mode 54 phase machine. */
	int32 AutoTestRealInputPhase = 0;
	double AutoTestRealInputPhaseStart = 0.0;
	FVector AutoTestRealInputPawnStart = FVector::ZeroVector;
	int32 AutoTestRealInputMoneyBefore = 0;
	int32 AutoTestRealInputXpBefore = 0;
	bool bAutoTestRealInputLmbDown = false;
	bool bAutoTestRealInputRmbDown = false;
	bool bAutoTestRealInputKeyA = false;
	bool bAutoTestRealInputKeyD = false;
	int32 AutoTestRealInputEscapePass = 0;
	/** Mode 46 live section: force timing/rate rules even while autotest is active. */
	bool bAutoTestEnforceCatchRules = false;
	/** Mode 51 live: drive SmartBot modern inputs after hook. */
	bool bAutoTestModernLiveFight = false;
	bool bAutoTestQuestQueued = false;
	bool bAutoTestJournalQueued = false;
	bool bAutoTestLakeWeatherQueued = false;
	/** Mode 59 phase machine. */
	int32 AutoTestAudioPhase = 0;
	double AutoTestAudioPhaseStart = 0.0;
	FVector AutoTestAudioPawnStart = FVector::ZeroVector;
	uint32 AutoTestAudioFootBefore = 0;
	uint32 AutoTestAudioOarBefore = 0;
	float AutoTestAudioMotorVolAtRest = 0.f;
	float AutoTestAudioBirdsBeforeNight = 0.f;
	/** Advances SelectSpeciesForBite RNG seed during mode 30/38/39 sample loops. */
	int32 AutoTestSpecies5LivePickIndex = 0;
	float AutoTestLogAccumulator = 0.f;
	FTimerHandle AutoTestReleaseTimerHandle;
	FTimerHandle AutoTestHookTimerHandle;
	FTimerHandle AutoTestCatchTimerHandle;
#endif
};
