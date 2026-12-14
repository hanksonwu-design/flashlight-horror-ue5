#include "HorrorGameMode.h"
#include "HorrorDirector.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

AHorrorGameMode::AHorrorGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = APlayerController::StaticClass();
}

void AHorrorGameMode::StartPlay()
{
	Super::StartPlay();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	GetWorld()->SpawnActor<AHorrorDirector>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
}
