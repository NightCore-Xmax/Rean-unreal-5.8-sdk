#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ReanTypes.h"
#include "ReanSubsystem.generated.h"

class FHttpRequestPtr;
class FHttpResponsePtr;

UCLASS(BlueprintType)
class REANSDK_API UReanSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    UFUNCTION(BlueprintCallable, Category="REAN|Authentication") bool WasStartedByLauncher() const;
    UFUNCTION(BlueprintCallable, Category="REAN|Authentication") void SignInWithLauncher(const FReanSignInDelegate& OnComplete);
    UFUNCTION(BlueprintCallable, Category="REAN|Authentication") void SignInWithDevice(const FReanDeviceCodeDelegate& OnCode, const FReanSignInDelegate& OnComplete);
    UFUNCTION(BlueprintCallable, Category="REAN|Authentication") void RestoreSession(const FReanSignInDelegate& OnComplete);
    UFUNCTION(BlueprintCallable, Category="REAN|Authentication") void SignInWithRefreshToken(const FString& RefreshToken, const FReanSignInDelegate& OnComplete);
    UFUNCTION(BlueprintCallable, Category="REAN|Authentication") void SignOut(const FReanActionDelegate& OnComplete);
    UFUNCTION(BlueprintPure, Category="REAN|Authentication") bool IsSignedIn() const { return !AccessToken.IsEmpty(); }
    UFUNCTION(BlueprintPure, Category="REAN|Authentication") FString GetRefreshToken() const { return CurrentRefreshToken; }
    UFUNCTION(BlueprintPure, Category="REAN|Authentication") FReanUser GetCurrentUser() const { return CurrentUser; }

    UFUNCTION(BlueprintCallable, Category="REAN|Friends") void GetFriends(const FReanFriendsDelegate& OnComplete);
    UFUNCTION(BlueprintCallable, Category="REAN|Presence") void SetActivity(const FReanActivity& Activity);
    UFUNCTION(BlueprintCallable, Category="REAN|Presence") void ClearActivity();
    UFUNCTION(BlueprintCallable, Category="REAN|Invites") void GetInvites(const FReanInvitesDelegate& OnComplete);
    UFUNCTION(BlueprintCallable, Category="REAN|Invites") void SendInvite(const FString& FriendId, const FString& LobbyId, const FString& Message, const FReanActionDelegate& OnComplete);
    UFUNCTION(BlueprintCallable, Category="REAN|Invites") void RespondToInvite(const FString& InviteId, bool bAccept, const FReanActionDelegate& OnComplete);

    UPROPERTY(BlueprintAssignable, Category="REAN|Events") FReanEventDelegate OnEvent;
    UPROPERTY(BlueprintAssignable, Category="REAN|Authentication") FReanSessionChangedDelegate OnSessionChanged;

private:
    using FRequestResult = TFunction<void(bool, const FString&, const FString&)>;
    FString AccessToken;
    FString CurrentRefreshToken;
    FString DeviceCode;
    FReanUser CurrentUser;
    FReanActivity ActiveActivity;
    FTimerHandle EventTimer;
    FTimerHandle ActivityTimer;
    FTimerHandle DevicePollTimer;
    int32 DevicePollInterval = 5;

    FString Url(const FString& Path) const;
    void Request(const FString& Method, const FString& Path, const FString& Body, bool bAuthenticated, FRequestResult Completion);
    void CompleteSignIn(const FString& Response, const FReanSignInDelegate& OnComplete);
    void StartEventPolling();
    void PollEvents();
    void SendActivityHeartbeat();
    void SaveRefreshToken();
    void LoadRefreshToken(const FReanSignInDelegate& OnComplete);
    static FReanUser ParseUser(const TSharedPtr<class FJsonObject>& Object);
};
