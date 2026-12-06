#pragma once

#include "CoreMinimal.h"
#include "ReanTypes.generated.h"

USTRUCT(BlueprintType)
struct REANSDK_API FReanUser
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FString Id;
    UPROPERTY(BlueprintReadOnly) FString DisplayName;
    UPROPERTY(BlueprintReadOnly) FString Username;
    UPROPERTY(BlueprintReadOnly) FString AvatarUrl;
};

USTRUCT(BlueprintType)
struct REANSDK_API FReanFriend
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FReanUser User;
    UPROPERTY(BlueprintReadOnly) FString Presence;
};

USTRUCT(BlueprintType)
struct REANSDK_API FReanActivity
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Details;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FString State;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FString PartyId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 PartySize = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 PartyMax = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bJoinable = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int64 StartedAt = 0;
};

USTRUCT(BlueprintType)
struct REANSDK_API FReanInvite
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FString Id;
    UPROPERTY(BlueprintReadOnly) FString SenderId;
    UPROPERTY(BlueprintReadOnly) FString LobbyId;
    UPROPERTY(BlueprintReadOnly) FString Message;
    UPROPERTY(BlueprintReadOnly) FString JoinSecret;
};

USTRUCT(BlueprintType)
struct REANSDK_API FReanEvent
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FString Type;
    UPROPERTY(BlueprintReadOnly) FString Id;
    UPROPERTY(BlueprintReadOnly) FString PayloadJson;
};

DECLARE_DYNAMIC_DELEGATE_ThreeParams(FReanSignInDelegate, bool, bSuccess, const FReanUser&, User, const FString&, Error);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FReanDeviceCodeDelegate, const FString&, UserCode, const FString&, VerificationUri);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FReanFriendsDelegate, bool, bSuccess, const TArray<FReanFriend>&, Friends);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FReanInvitesDelegate, bool, bSuccess, const TArray<FReanInvite>&, Invites);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FReanActionDelegate, bool, bSuccess, const FString&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FReanEventDelegate, const FReanEvent&, Event);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FReanSessionChangedDelegate, bool, bSignedIn, const FString&, RefreshToken);
