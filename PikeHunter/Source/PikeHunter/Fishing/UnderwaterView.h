// Pike Hunter - local SceneCapture PiP of the lure / approach fish (no replication).

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Fishing/UnderwaterSettings.h"
#include "UnderwaterView.generated.h"

class AFishApproachVisual;
class ALure;
class UFishingComponent;
class UInstancedStaticMeshComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UUnderwaterWidget;

UCLASS(ClassGroup=(Fishing), meta=(BlueprintSpawnableComponent))
class UUnderwaterViewComponent : public USceneComponent
{
	GENERATED_BODY()

public:

	UUnderwaterViewComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Drive from fishing state / lure. Safe to call every tick. */
	void SyncFromFishing(UFishingComponent* Fish, float DeltaTime);

	UFUNCTION(BlueprintPure, Category="Underwater")
	bool IsCaptureActive() const { return bCaptureActive; }

	UFUNCTION(BlueprintPure, Category="Underwater")
	bool IsWidgetVisible() const { return bWidgetWanted; }

	UFUNCTION(BlueprintPure, Category="Underwater")
	UTextureRenderTarget2D* GetRenderTarget() const { return RenderTarget; }

	UFUNCTION(BlueprintPure, Category="Underwater")
	float GetCaptureHz() const { return LastCaptureHz; }

	UFUNCTION(BlueprintPure, Category="Underwater")
	AFishApproachVisual* GetApproachFish() const { return ApproachFish; }

	UFUNCTION(BlueprintPure, Category="Underwater")
	EUnderwaterViewMode GetViewMode() const { return FPikeUnderwaterSettings::Get(); }

	void SetViewMode(EUnderwaterViewMode Mode);

	/** Skip fade; used by stage shots / autotest. bCloseFraming = mouth/lure close-up (~40 cm). */
	void ForceShowForShot(bool bShow, bool bCloseFraming = false);

	/** Spawn / force approach fish near lure (stage shots). */
	AFishApproachVisual* EnsureApproachFish(FName SpeciesId, float LengthCm, const FVector& LureLoc);

	void DestroyApproachFish();

	/** Autotest helpers. */
	bool HasValidRenderTargetSize() const;
	int32 CountLocalFishActors() const;
	FVector GetLastCameraLocation() const { return SmoothedCamLoc; }
	FRotator GetLastCameraRotation() const { return LastCamRot; }

	UUnderwaterWidget* GetWidget() const { return Widget; }

	/** Flash fullscreen for FullscreenFlash mode (bite / land). */
	void TriggerFullscreenFlash();
	bool IsFullscreenFlashActive() const { return FullscreenFlashLeft > 0.f; }
	void DismissFullscreenFlash();

protected:

	/** Create Capture/Bubbles at runtime on the owner Root (avoids template-attachment ensure). */
	void EnsureRuntimeComponents();
	void EnsureCaptureResources();
	void ReleaseCaptureResources();
	void SetCaptureEnabled(bool bEnable);
	void UpdateCamera(const FVector& LureLoc, const FVector* OptionalFishLoc, float DeltaTime);
	void UpdateParticles(float DeltaTime);
	void EnsureWidget();
	void UpdateWidgetVisibility(float DeltaTime);
	bool ShouldShowWindow(UFishingComponent* Fish) const;
	bool IsMenuBlocking() const;
	FName PickPlaceholderSpecies() const;
	float ResolveSurfaceZ(const FVector& Near) const;
	float ResolveBottomZ(const FVector& Near) const;
	void ApplyCapturePostProcess(float FocusDistanceCm);

	UPROPERTY()
	TObjectPtr<USceneCaptureComponent2D> Capture;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Bubbles;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> RenderTarget;

	UPROPERTY()
	TObjectPtr<UUnderwaterWidget> Widget;

	UPROPERTY()
	TObjectPtr<AFishApproachVisual> ApproachFish;

	bool bLocallyActive = false;
	bool bCaptureActive = false;
	bool bWidgetWanted = false;
	bool bForceShow = false;
	bool bForceCloseFraming = false;
	float CaptureAccumulator = 0.f;
	float LastCaptureHz = 0.f;
	float CapturesInWindow = 0.f;
	float CaptureWindowTime = 0.f;
	float HideFadeLeft = 0.f;
	float WidgetOpacity = 0.f;
	float FullscreenFlashLeft = 0.f;
	float ApproachLeadSeconds = 4.f;
	float TimeLureInWater = 0.f;
	bool bApproachSpawnedThisWait = false;

	FVector SmoothedCamLoc = FVector::ZeroVector;
	FRotator LastCamRot = FRotator::ZeroRotator;
	bool bCamInitialized = false;

	enum class EParticleKind : uint8
	{
		Bubble,
		Snow
	};

	struct FUwParticle
	{
		FVector Offset = FVector::ZeroVector;
		float Speed = 20.f;
		float Phase = 0.f;
		float Scale = 0.04f;
		EParticleKind Kind = EParticleKind::Bubble;
	};
	TArray<FUwParticle> ParticleState;

	static constexpr int32 BubbleCount = 16;
	static constexpr int32 SnowCount = 36;
	static constexpr float MaxCaptureHz = 30.f;
	static constexpr int32 RTWidth = 480;
	static constexpr int32 RTHeight = 270;
};
