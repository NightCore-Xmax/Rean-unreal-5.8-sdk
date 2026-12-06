#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ReanSettings.generated.h"

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="REAN SDK"))
class REANSDK_API UReanSettings : public UDeveloperSettings
{
    GENERATED_BODY()
public:
    UPROPERTY(Config, EditAnywhere, Category="REAN", meta=(DisplayName="Client ID")) FString ClientId;
    UPROPERTY(Config, EditAnywhere, Category="REAN", meta=(DisplayName="API Base URL")) FString ApiBaseUrl = TEXT("https://api.reanstudios.com");
    UPROPERTY(Config, EditAnywhere, Category="REAN", meta=(DisplayName="OAuth Scopes")) FString Scopes = TEXT("openid profile offline_access friends.read presence.read presence.write invites");
    UPROPERTY(Config, EditAnywhere, Category="REAN") bool bSaveSession = true;
    UPROPERTY(Config, EditAnywhere, Category="REAN", meta=(ClampMin="1")) int32 EventPollSeconds = 10;
    virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
