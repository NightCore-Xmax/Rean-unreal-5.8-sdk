#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "ReanSessionSave.generated.h"

UCLASS()
class REANSDK_API UReanSessionSave : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() FString RefreshToken;
};
