#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "HorrorGameMode.generated.h"

UCLASS()
class AHorrorGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AHorrorGameMode();
	virtual void StartPlay() override;
};
