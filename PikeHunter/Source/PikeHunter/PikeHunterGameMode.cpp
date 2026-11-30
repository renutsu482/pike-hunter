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

	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!CubeMesh)
	{
		UE_LOG(LogPikeGameMode, Error, TEXT("EnsureRockFoliageBlocksPawns: missing Engine cube"));
		return;
	}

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

			ISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			ISM->SetCollisionObjectType(ECC_WorldStatic);
			ISM->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			ISM->SetCollisionResponseToAllChannels(ECR_Block);
			ISM->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
			ISM->RecreatePhysicsState();
			++FixedComponents;

			const float SphereR = ISM->GetStaticMesh()->GetBounds().SphereRadius;
			const int32 Count = ISM->GetInstanceCount();
			for (int32 Idx = 0; Idx < Count; ++Idx)
			{
				FTransform Xform;
				if (!ISM->GetInstanceTransform(Idx, Xform, true))
				{
					continue;
				}

				const float ScaleMax = Xform.GetScale3D().GetAbsMax();
				// Large enough that pawn sweeps cannot step over (MaxStepHeight ~45).
				const float Radius = FMath::Clamp(SphereR * ScaleMax * 0.55f, 140.f, 450.f);
				const float CubeScale = (Radius * 2.f) / 100.f;

				FVector Loc = Xform.GetLocation();
				FHitResult GroundHit;
				FCollisionQueryParams GroundParams(SCENE_QUERY_STAT(RockProxyGround), false);
				if (World->LineTraceSingleByChannel(
					GroundHit,
					Loc + FVector(0.f, 0.f, 500.f),
					Loc + FVector(0.f, 0.f, -2000.f),
					ECC_Visibility,
					GroundParams))
				{
					Loc.Z = GroundHit.ImpactPoint.Z + Radius;
				}
				else
				{
					Loc.Z += Radius * 0.5f;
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
				Proxy->SetActorScale3D(FVector(CubeScale));

				UStaticMeshComponent* MeshComp = Proxy->GetStaticMeshComponent();
				if (MeshComp)
				{
					MeshComp->SetMobility(EComponentMobility::Movable);
					MeshComp->SetStaticMesh(CubeMesh);
					MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
					MeshComp->SetCollisionObjectType(ECC_WorldStatic);
					MeshComp->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
					MeshComp->SetCollisionResponseToAllChannels(ECR_Block);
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
		TEXT("EnsureRockFoliageBlocksPawns: ISMs=%d proxyActors=%d"),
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
