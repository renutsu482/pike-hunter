// Copyright Epic Games, Inc. All Rights Reserved.

#include "PikeHunterGameMode.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogPikeGameMode, Log, All);

APikeHunterGameMode::APikeHunterGameMode()
{
	// stub
}

void APikeHunterGameMode::BeginPlay()
{
	Super::BeginPlay();
	EnsureRockFoliageBlocksPawns();
}

void APikeHunterGameMode::EnsureRockFoliageBlocksPawns()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	static const TCHAR* RockNames[] = {
		TEXT("SM_Granite_Rock"),
		TEXT("SM_Nordic_Forest_Cluster_Rock_Small"),
		TEXT("SM_Mossy_Rock_Formation")
	};

	// Low climbable dome proxies sized to each rock (never oversized cubes).
	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!SphereMesh)
	{
		UE_LOG(LogPikeGameMode, Error, TEXT("EnsureRockFoliageBlocksPawns: missing Engine sphere"));
		return;
	}

	constexpr float EngineSphereRadius = 50.f; // BasicShapes/Sphere diameter 100

	int32 FixedComponents = 0;
	int32 ProxyActors = 0;

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TInlineComponentArray<UInstancedStaticMeshComponent*> ISMs(*It);
		for (UInstancedStaticMeshComponent* ISM : ISMs)
		{
			if (!ISM || !ISM->GetStaticMesh())
			{
				continue;
			}

			const FString MeshName = ISM->GetStaticMesh()->GetName();
			bool bRock = false;
			for (const TCHAR* Name : RockNames)
			{
				if (MeshName.Contains(Name))
				{
					bRock = true;
					break;
				}
			}
			if (!bRock)
			{
				continue;
			}

			// Pawn collision comes from sized sphere proxies only.
			ISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			ISM->SetCollisionObjectType(ECC_WorldStatic);
			ISM->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			ISM->SetCollisionResponseToAllChannels(ECR_Block);
			ISM->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			ISM->RecreatePhysicsState();
			++FixedComponents;

			const FBoxSphereBounds MeshBounds = ISM->GetStaticMesh()->GetBounds();
			const int32 Count = ISM->GetInstanceCount();
			for (int32 Idx = 0; Idx < Count; ++Idx)
			{
				FTransform Xform;
				if (!ISM->GetInstanceTransform(Idx, Xform, true))
				{
					continue;
				}

				const FVector AbsScale = Xform.GetScale3D().GetAbs();
				const FVector Extent(
					MeshBounds.BoxExtent.X * AbsScale.X,
					MeshBounds.BoxExtent.Y * AbsScale.Y,
					MeshBounds.BoxExtent.Z * AbsScale.Z);

				// Wide footprint, short height: full proxy height stays under MaxStepHeight
				// so the pawn steps onto the dome instead of hitting a vertical equator wall.
				const float HorizR = FMath::Max(FMath::Max(static_cast<float>(Extent.X), static_cast<float>(Extent.Y)), 10.f) * 0.88f;
				const float RockHalfH = FMath::Max(static_cast<float>(Extent.Z), 10.f);
				const float VertR = FMath::Clamp(RockHalfH * 0.45f, 18.f, 32.f); // full H ≤ 64 cm

				const float XYScale = HorizR / EngineSphereRadius;
				const float ZScale = VertR / EngineSphereRadius;

				// Keep XY on the instance; settle Z so the short dome sits on local ground.
				FVector Loc = Xform.GetLocation();
				FHitResult GroundHit;
				FCollisionQueryParams GroundParams(SCENE_QUERY_STAT(RockProxyGround), false);
				if (World->LineTraceSingleByChannel(
					GroundHit,
					FVector(Loc.X, Loc.Y, Loc.Z + FMath::Max(RockHalfH, 100.f) + 200.f),
					FVector(Loc.X, Loc.Y, Loc.Z - 2500.f),
					ECC_Visibility,
					GroundParams))
				{
					Loc.Z = GroundHit.ImpactPoint.Z + VertR;
				}
				else
				{
					Loc.Z = Loc.Z - RockHalfH + VertR;
				}

				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Params.Owner = this;

				AStaticMeshActor* Proxy = World->SpawnActor<AStaticMeshActor>(
					Loc, FRotator::ZeroRotator, Params);
				if (!Proxy)
				{
					continue;
				}

				Proxy->SetActorLabel(TEXT("RockCollisionProxy"));
				Proxy->SetActorHiddenInGame(true);
				Proxy->SetActorEnableCollision(true);
				Proxy->SetActorScale3D(FVector(XYScale, XYScale, ZScale));

				UStaticMeshComponent* MeshComp = Proxy->GetStaticMeshComponent();
				if (MeshComp)
				{
					MeshComp->SetMobility(EComponentMobility::Movable);
					MeshComp->SetStaticMesh(SphereMesh);
					MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
					MeshComp->SetCollisionObjectType(ECC_WorldStatic);
					// Pawn (+ physics bodies) only — do not clip fishing line traces / visibility.
					MeshComp->SetCollisionResponseToAllChannels(ECR_Ignore);
					MeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
					MeshComp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
					MeshComp->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
					MeshComp->SetGenerateOverlapEvents(false);
					MeshComp->SetCastShadow(false);
					MeshComp->SetHiddenInGame(true);
					MeshComp->RecreatePhysicsState();
				}
				++ProxyActors;
			}
		}
	}

	UE_LOG(LogPikeGameMode, Log,
		TEXT("EnsureRockFoliageBlocksPawns: ISMs=%d proxyActors=%d (sphere dome)"),
		FixedComponents, ProxyActors);
}

int32 APikeHunterGameMode::GetRoomPlayerCap() const
{
	int32 Cap = 4;
	if (const IOnlineSessionPtr Sessions = Online::GetSessionInterface(GetWorld()))
	{
		if (const FNamedOnlineSession* Named = Sessions->GetNamedSession(NAME_GameSession))
		{
			if (Named->SessionSettings.NumPublicConnections > 0)
			{
				Cap = Named->SessionSettings.NumPublicConnections;
			}
		}
	}
	return FMath::Clamp(Cap, 1, 4);
}

void APikeHunterGameMode::PreLogin(
	const FString& Options,
	const FString& Address,
	const FUniqueNetIdRepl& UniqueId,
	FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (!ErrorMessage.IsEmpty())
	{
		return;
	}

	const int32 Cap = GetRoomPlayerCap();
	if (GetNumPlayers() >= Cap)
	{
		ErrorMessage = TEXT("Room is full");
	}
}
