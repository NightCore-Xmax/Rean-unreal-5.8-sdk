#include "ReanSubsystem.h"
#include "ReanSettings.h"
#include "ReanSessionSave.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Json.h"
#include "JsonUtilities.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

namespace
{
    constexpr TCHAR SessionSlot[] = TEXT("ReanSession");
    constexpr int32 UserIndex = 0;
    TSharedPtr<FJsonObject> ParseObject(const FString& Text)
    {
        TSharedPtr<FJsonObject> Result;
        const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
        FJsonSerializer::Deserialize(Reader, Result);
        return Result;
    }
    FString ReadString(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key)
    {
        FString Value;
        if (Object.IsValid()) Object->TryGetStringField(Key, Value);
        return Value;
    }
}

void UReanSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    const UReanSettings* Settings = GetDefault<UReanSettings>();
    if (Settings && Settings->bSaveSession) LoadRefreshToken(FReanSignInDelegate());
}

void UReanSubsystem::Deinitialize()
{
    if (GetGameInstance())
    {
        GetGameInstance()->GetTimerManager().ClearTimer(EventTimer);
        GetGameInstance()->GetTimerManager().ClearTimer(ActivityTimer);
        GetGameInstance()->GetTimerManager().ClearTimer(DevicePollTimer);
    }
    AccessToken.Empty();
    Super::Deinitialize();
}

FString UReanSubsystem::Url(const FString& Path) const
{
    const UReanSettings* Settings = GetDefault<UReanSettings>();
    FString Base = Settings ? Settings->ApiBaseUrl : TEXT("https://api.reanstudios.com");
    while (Base.EndsWith(TEXT("/"))) Base.LeftChopInline(1);
    return Base + (Path.StartsWith(TEXT("/")) ? Path : TEXT("/") + Path);
}

void UReanSubsystem::Request(const FString& Method, const FString& Path, const FString& Body, bool bAuthenticated, FRequestResult Completion)
{
    const UReanSettings* Settings = GetDefault<UReanSettings>();
    if (!Settings || Settings->ClientId.IsEmpty())
    {
        Completion(false, TEXT(""), TEXT("REAN Client ID is not configured in Project Settings > Plugins > REAN SDK."));
        return;
    }
    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Http = FHttpModule::Get().CreateRequest();
    Http->SetURL(Url(Path));
    Http->SetVerb(Method);
    Http->SetHeader(TEXT("Accept"), TEXT("application/json"));
    Http->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
    Http->SetHeader(TEXT("X-Client-Id"), Settings->ClientId);
    if (bAuthenticated && !AccessToken.IsEmpty()) Http->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AccessToken);
    if (!Body.IsEmpty()) Http->SetContentAsString(Body);
    Http->OnProcessRequestComplete().BindLambda([Completion = MoveTemp(Completion)](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected) mutable
    {
        if (!bConnected || !Response)
        {
            Completion(false, TEXT(""), TEXT("Could not connect to the REAN service."));
            return;
        }
        const int32 Code = Response->GetResponseCode();
        const FString Content = Response->GetContentAsString();
        Completion(Code >= 200 && Code < 300, Content, Code >= 200 && Code < 300 ? TEXT("") : FString::Printf(TEXT("REAN request failed (HTTP %d): %s"), Code, *Content));
    });
    if (!Http->ProcessRequest()) Completion(false, TEXT(""), TEXT("The HTTP request could not be started."));
}

bool UReanSubsystem::WasStartedByLauncher() const
{
    FString AuthCode;
    return FParse::Value(FCommandLine::Get(), TEXT("-ReanAuthCode="), AuthCode) && !AuthCode.IsEmpty();
}

void UReanSubsystem::SignInWithLauncher(const FReanSignInDelegate& OnComplete)
{
    FString AuthCode;
    if (!FParse::Value(FCommandLine::Get(), TEXT("-ReanAuthCode="), AuthCode) || AuthCode.IsEmpty())
    {
        OnComplete.ExecuteIfBound(false, FReanUser(), TEXT("No -ReanAuthCode was provided by the launcher."));
        return;
    }
    TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("code"), AuthCode);
    FString Body; TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Body); FJsonSerializer::Serialize(Json.ToSharedRef(), Writer);
    Request(TEXT("POST"), TEXT("/oauth/token/launcher"), Body, false, [this, OnComplete](bool bOk, const FString& Content, const FString& Error)
    {
        if (!bOk) { OnComplete.ExecuteIfBound(false, FReanUser(), Error); return; }
        CompleteSignIn(Content, OnComplete);
    });
}

void UReanSubsystem::SignInWithDevice(const FReanDeviceCodeDelegate& OnCode, const FReanSignInDelegate& OnComplete)
{
    TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
    const UReanSettings* Settings = GetDefault<UReanSettings>();
    Json->SetStringField(TEXT("scopes"), Settings->Scopes);
    FString Body; TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Body); FJsonSerializer::Serialize(Json.ToSharedRef(), Writer);
    Request(TEXT("POST"), TEXT("/oauth/device/code"), Body, false, [this, OnCode, OnComplete](bool bOk, const FString& Content, const FString& Error)
    {
        if (!bOk) { OnComplete.ExecuteIfBound(false, FReanUser(), Error); return; }
        TSharedPtr<FJsonObject> Data = ParseObject(Content);
        DeviceCode = ReadString(Data, TEXT("device_code"));
        const FString UserCode = ReadString(Data, TEXT("user_code"));
        FString Verify = ReadString(Data, TEXT("verification_uri"));
        if (Verify.IsEmpty()) Verify = TEXT("https://reanstudios.com/activate");
        DevicePollInterval = Data.IsValid() && Data->HasField(TEXT("interval")) ? FMath::Max(1, (int32)Data->GetNumberField(TEXT("interval"))) : 5;
        if (DeviceCode.IsEmpty()) { OnComplete.ExecuteIfBound(false, FReanUser(), TEXT("The device authorization response did not contain a device_code.")); return; }
        OnCode.ExecuteIfBound(UserCode, Verify);
        GetGameInstance()->GetTimerManager().SetTimer(DevicePollTimer, FTimerDelegate::CreateWeakLambda(this, [this, OnComplete]()
        {
            TSharedPtr<FJsonObject> Poll = MakeShared<FJsonObject>(); Poll->SetStringField(TEXT("device_code"), DeviceCode);
            FString PollBody; TSharedRef<TJsonWriter<>> PollWriter = TJsonWriterFactory<>::Create(&PollBody); FJsonSerializer::Serialize(Poll.ToSharedRef(), PollWriter);
            Request(TEXT("POST"), TEXT("/oauth/device/token"), PollBody, false, [this, OnComplete](bool bPollOk, const FString& PollContent, const FString& PollError)
            {
                if (!bPollOk)
                {
                    if (PollError.Contains(TEXT("authorization_pending")) || PollError.Contains(TEXT("slow_down"))) return;
                    GetGameInstance()->GetTimerManager().ClearTimer(DevicePollTimer);
                    OnComplete.ExecuteIfBound(false, FReanUser(), PollError); return;
                }
                GetGameInstance()->GetTimerManager().ClearTimer(DevicePollTimer);
                CompleteSignIn(PollContent, OnComplete);
            });
        }), DevicePollInterval, true);
    });
}

void UReanSubsystem::RestoreSession(const FReanSignInDelegate& OnComplete)
{
    if (!CurrentRefreshToken.IsEmpty()) SignInWithRefreshToken(CurrentRefreshToken, OnComplete);
    else LoadRefreshToken(OnComplete);
}

void UReanSubsystem::LoadRefreshToken(const FReanSignInDelegate& OnComplete)
{
    if (!UGameplayStatics::DoesSaveGameExist(SessionSlot, UserIndex))
    {
        if (OnComplete.IsBound()) OnComplete.Execute(false, FReanUser(), TEXT("No saved REAN session."));
        return;
    }
    UReanSessionSave* Save = Cast<UReanSessionSave>(UGameplayStatics::LoadGameFromSlot(SessionSlot, UserIndex));
    if (!Save || Save->RefreshToken.IsEmpty())
    {
        if (OnComplete.IsBound()) OnComplete.Execute(false, FReanUser(), TEXT("No saved REAN refresh token."));
        return;
    }
    CurrentRefreshToken = Save->RefreshToken;
    if (OnComplete.IsBound()) SignInWithRefreshToken(CurrentRefreshToken, OnComplete);
}

void UReanSubsystem::SignInWithRefreshToken(const FString& RefreshToken, const FReanSignInDelegate& OnComplete)
{
    TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>(); Json->SetStringField(TEXT("refresh_token"), RefreshToken);
    FString Body; TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Body); FJsonSerializer::Serialize(Json.ToSharedRef(), Writer);
    Request(TEXT("POST"), TEXT("/oauth/token/refresh"), Body, false, [this, OnComplete](bool bOk, const FString& Content, const FString& Error)
    {
        if (!bOk) { OnComplete.ExecuteIfBound(false, FReanUser(), Error); return; }
        CompleteSignIn(Content, OnComplete);
    });
}

FReanUser UReanSubsystem::ParseUser(const TSharedPtr<FJsonObject>& Object)
{
    FReanUser User;
    User.Id = ReadString(Object, TEXT("id")); User.DisplayName = ReadString(Object, TEXT("display_name"));
    if (User.DisplayName.IsEmpty()) User.DisplayName = ReadString(Object, TEXT("name"));
    User.Username = ReadString(Object, TEXT("username")); User.AvatarUrl = ReadString(Object, TEXT("avatar_url"));
    return User;
}

void UReanSubsystem::CompleteSignIn(const FString& Response, const FReanSignInDelegate& OnComplete)
{
    TSharedPtr<FJsonObject> Data = ParseObject(Response);
    if (!Data.IsValid()) { OnComplete.ExecuteIfBound(false, FReanUser(), TEXT("Invalid token response from REAN.")); return; }
    AccessToken = ReadString(Data, TEXT("access_token")); CurrentRefreshToken = ReadString(Data, TEXT("refresh_token"));
    const TSharedPtr<FJsonObject>* UserObject = nullptr;
    if (Data->TryGetObjectField(TEXT("user"), UserObject)) CurrentUser = ParseUser(*UserObject);
    if (AccessToken.IsEmpty()) { OnComplete.ExecuteIfBound(false, FReanUser(), TEXT("Token response did not contain access_token.")); return; }
    SaveRefreshToken(); StartEventPolling();
    OnSessionChanged.Broadcast(true, CurrentRefreshToken);
    OnComplete.ExecuteIfBound(true, CurrentUser, TEXT(""));
}

void UReanSubsystem::SaveRefreshToken()
{
    const UReanSettings* Settings = GetDefault<UReanSettings>();
    if (!Settings || !Settings->bSaveSession || CurrentRefreshToken.IsEmpty()) return;
    UReanSessionSave* Save = Cast<UReanSessionSave>(UGameplayStatics::CreateSaveGameObject(UReanSessionSave::StaticClass()));
    Save->RefreshToken = CurrentRefreshToken;
    UGameplayStatics::SaveGameToSlot(Save, SessionSlot, UserIndex);
}

void UReanSubsystem::SignOut(const FReanActionDelegate& OnComplete)
{
    ClearActivity();
    if (AccessToken.IsEmpty())
    {
        CurrentRefreshToken.Empty(); CurrentUser = FReanUser(); UGameplayStatics::DeleteGameInSlot(SessionSlot, UserIndex);
        OnSessionChanged.Broadcast(false, TEXT("")); OnComplete.ExecuteIfBound(true, TEXT("")); return;
    }
    Request(TEXT("POST"), TEXT("/oauth/revoke"), TEXT("{}"), true, [this, OnComplete](bool, const FString&, const FString&)
    {
        AccessToken.Empty(); CurrentRefreshToken.Empty(); CurrentUser = FReanUser();
        if (GetGameInstance()) GetGameInstance()->GetTimerManager().ClearTimer(EventTimer);
        UGameplayStatics::DeleteGameInSlot(SessionSlot, UserIndex);
        OnSessionChanged.Broadcast(false, TEXT("")); OnComplete.ExecuteIfBound(true, TEXT(""));
    });
}

void UReanSubsystem::GetFriends(const FReanFriendsDelegate& OnComplete)
{
    Request(TEXT("GET"), TEXT("/v1/friends"), TEXT(""), true, [OnComplete](bool bOk, const FString& Content, const FString&)
    {
        TArray<FReanFriend> Results;
        TSharedPtr<FJsonObject> Data = ParseObject(Content); const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
        if (Data.IsValid() && Data->TryGetArrayField(TEXT("friends"), Items)) for (const TSharedPtr<FJsonValue>& Item : *Items)
        {
            const TSharedPtr<FJsonObject> Entry = Item->AsObject(); FReanFriend Friend;
            const TSharedPtr<FJsonObject>* User = nullptr;
            if (Entry->TryGetObjectField(TEXT("user"), User)) Friend.User = ParseUser(*User); else Friend.User = ParseUser(Entry);
            Friend.Presence = ReadString(Entry, TEXT("presence")); Results.Add(Friend);
        }
        OnComplete.ExecuteIfBound(bOk, Results);
    });
}

void UReanSubsystem::SetActivity(const FReanActivity& Activity)
{
    ActiveActivity = Activity;
    SendActivityHeartbeat();
    if (GetGameInstance()) GetGameInstance()->GetTimerManager().SetTimer(ActivityTimer, this, &UReanSubsystem::SendActivityHeartbeat, 60.f, true);
}

void UReanSubsystem::SendActivityHeartbeat()
{
    if (!IsSignedIn()) return;
    TSharedPtr<FJsonObject> Activity = MakeShared<FJsonObject>();
    Activity->SetStringField(TEXT("details"), ActiveActivity.Details);
    Activity->SetStringField(TEXT("state"), ActiveActivity.State);
    Activity->SetStringField(TEXT("party_id"), ActiveActivity.PartyId);
    Activity->SetNumberField(TEXT("party_size"), ActiveActivity.PartySize);
    Activity->SetNumberField(TEXT("party_max"), ActiveActivity.PartyMax);
    Activity->SetBoolField(TEXT("joinable"), ActiveActivity.bJoinable);
    Activity->SetNumberField(TEXT("started_at"), ActiveActivity.StartedAt);
    FString Body;
    TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Body);
    FJsonSerializer::Serialize(Activity.ToSharedRef(), Writer);
    Request(TEXT("PUT"), TEXT("/v1/presence"), Body, true, [](bool, const FString&, const FString&) {});
}

void UReanSubsystem::ClearActivity()
{
    if (GetGameInstance()) GetGameInstance()->GetTimerManager().ClearTimer(ActivityTimer);
    if (!AccessToken.IsEmpty()) Request(TEXT("DELETE"), TEXT("/v1/presence"), TEXT(""), true, [](bool, const FString&, const FString&) {});
    ActiveActivity = FReanActivity();
}

void UReanSubsystem::GetInvites(const FReanInvitesDelegate& OnComplete)
{
    Request(TEXT("GET"), TEXT("/v1/invites"), TEXT(""), true, [OnComplete](bool bOk, const FString& Content, const FString&)
    {
        TArray<FReanInvite> Results; TSharedPtr<FJsonObject> Data = ParseObject(Content); const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
        if (Data.IsValid() && Data->TryGetArrayField(TEXT("invites"), Items)) for (const TSharedPtr<FJsonValue>& Item : *Items)
        {
            TSharedPtr<FJsonObject> O = Item->AsObject(); FReanInvite I; I.Id=ReadString(O,TEXT("id")); I.SenderId=ReadString(O,TEXT("sender_id")); I.LobbyId=ReadString(O,TEXT("lobby_id")); I.Message=ReadString(O,TEXT("message")); I.JoinSecret=ReadString(O,TEXT("join_secret")); Results.Add(I);
        }
        OnComplete.ExecuteIfBound(bOk, Results);
    });
}

void UReanSubsystem::SendInvite(const FString& FriendId, const FString& LobbyId, const FString& Message, const FReanActionDelegate& OnComplete)
{
    TSharedPtr<FJsonObject> O=MakeShared<FJsonObject>(); O->SetStringField(TEXT("friend_id"),FriendId); O->SetStringField(TEXT("lobby_id"),LobbyId); O->SetStringField(TEXT("message"),Message);
    FString Body; TSharedRef<TJsonWriter<>> W=TJsonWriterFactory<>::Create(&Body); FJsonSerializer::Serialize(O.ToSharedRef(),W);
    Request(TEXT("POST"),TEXT("/v1/invites"),Body,true,[OnComplete](bool bOk,const FString&,const FString& Error){OnComplete.ExecuteIfBound(bOk,Error);});
}

void UReanSubsystem::RespondToInvite(const FString& InviteId, bool bAccept, const FReanActionDelegate& OnComplete)
{
    TSharedPtr<FJsonObject> O=MakeShared<FJsonObject>(); O->SetBoolField(TEXT("accept"),bAccept);
    FString Body; TSharedRef<TJsonWriter<>> W=TJsonWriterFactory<>::Create(&Body); FJsonSerializer::Serialize(O.ToSharedRef(),W);
    Request(TEXT("POST"),FString::Printf(TEXT("/v1/invites/%s/respond"),*FGenericPlatformHttp::UrlEncode(InviteId)),Body,true,[OnComplete](bool bOk,const FString& Content,const FString& Error)
    {
        const TSharedPtr<FJsonObject> Data=ParseObject(Content); const FString Join=ReadString(Data,TEXT("join_secret"));
        OnComplete.ExecuteIfBound(bOk,bOk ? Join : Error);
    });
}

void UReanSubsystem::StartEventPolling()
{
    if (!GetGameInstance()) return;
    const UReanSettings* Settings=GetDefault<UReanSettings>();
    GetGameInstance()->GetTimerManager().SetTimer(EventTimer,this,&UReanSubsystem::PollEvents,FMath::Max(1,Settings->EventPollSeconds),true);
}

void UReanSubsystem::PollEvents()
{
    if (!IsSignedIn()) return;
    Request(TEXT("GET"),TEXT("/v1/events"),TEXT(""),true,[this](bool bOk,const FString& Content,const FString&)
    {
        if (!bOk) return;
        const TSharedPtr<FJsonObject> Data=ParseObject(Content); const TArray<TSharedPtr<FJsonValue>>* Items=nullptr;
        if (Data.IsValid() && Data->TryGetArrayField(TEXT("events"),Items)) for(const TSharedPtr<FJsonValue>& Item:*Items)
        {
            const TSharedPtr<FJsonObject> O=Item->AsObject(); FReanEvent Event; Event.Type=ReadString(O,TEXT("type")); Event.Id=ReadString(O,TEXT("id"));
            const TSharedPtr<FJsonObject>* Payload=nullptr; if(O->TryGetObjectField(TEXT("payload"),Payload)){TSharedRef<TJsonWriter<>> W=TJsonWriterFactory<>::Create(&Event.PayloadJson);FJsonSerializer::Serialize(*Payload,W);}
            OnEvent.Broadcast(Event);
        }
    });
}
