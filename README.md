# REAN Unreal Engine SDK

A Game Instance Subsystem with Blueprint nodes and a C++ API for REAN authentication, friends, presence, invites, and polled events. The plugin uses Unreal's HTTP, JSON, and DeveloperSettings modules only; it has no third-party runtime dependencies. Target: Unreal Engine 5.8.

> **Preview / integration status:** This repository contains the SDK implementation but has not been compiled against an Unreal Engine 5.8 installation or validated against a live REAN tenant. The service route and payload contract must match the REAN API deployment. Please report build or API incompatibilities with the engine version and sanitized response/error details.

## Install

1. Clone or download this repository into `<YourProject>/Plugins/ReanSDK` (or copy the repository contents into that directory).
2. Regenerate project files and build your project with Unreal Engine 5.8.
3. Open **Project Settings → Plugins → REAN SDK** and enter the client ID issued for your application.
4. Review the API Base URL and scopes for your environment. Do not put a client secret in a game client.

The settings page writes values to `Config/DefaultGame.ini`:

```ini
[/Script/ReanSDK.ReanSettings]
ClientId=rean_xxxxxxxxxxxxxxxxxxxxxxxx
ApiBaseUrl=https://api.reanstudios.com
Scopes=openid profile offline_access friends.read presence.read presence.write invites
bSaveSession=True
EventPollSeconds=10
```

## Authentication

Get the subsystem from the game instance. Bind delegates to `UFUNCTION()` callbacks for Blueprint dynamic delegates.

```cpp
#include "ReanSubsystem.h"

void AMyGameMode::BeginPlay()
{
    Super::BeginPlay();
    UReanSubsystem* Rean = GetGameInstance()->GetSubsystem<UReanSubsystem>();
    FReanSignInDelegate Done;
    Done.BindDynamic(this, &AMyGameMode::OnReanSignedIn);
    if (Rean->WasStartedByLauncher()) Rean->SignInWithLauncher(Done);
    else Rean->RestoreSession(Done);
}

UFUNCTION()
void AMyGameMode::OnReanSignedIn(bool bSuccess, const FReanUser& User, const FString& Error)
{
    if (!bSuccess)
    {
        FReanDeviceCodeDelegate Code;
        Code.BindDynamic(this, &AMyGameMode::ShowReanCode);
        FReanSignInDelegate Done;
        Done.BindDynamic(this, &AMyGameMode::OnReanSignedIn);
        GetGameInstance()->GetSubsystem<UReanSubsystem>()->SignInWithDevice(Code, Done);
        return;
    }
    UE_LOG(LogTemp, Log, TEXT("Signed in as %s"), *User.DisplayName);
}
```

`SignInWithDevice` returns a user code and verification URL, then polls authorization until completion. `-ReanAuthCode=<code>` is consumed by the launcher flow. When `bSaveSession=True`, refresh tokens are stored in Unreal's local SaveGame slot (`ReanSession`); this is convenient but is **not platform secure storage**. Set it to false and use `OnSessionChanged` plus `GetRefreshToken()` to store tokens in platform secure storage. Never log access or refresh tokens.

## Friends, presence, and invites

```cpp
FReanFriendsDelegate Friends;
Friends.BindDynamic(this, &AMyHUD::OnFriends);
Rean->GetFriends(Friends);

FReanActivity Activity;
Activity.Details = TEXT("Ranked");
Activity.State = TEXT("Round 1");
Activity.PartyId = LobbyId;
Activity.PartySize = 1;
Activity.PartyMax = 5;
Activity.bJoinable = true;
Activity.StartedAt = FDateTime::UtcNow().ToUnixTimestamp();
Rean->SetActivity(Activity); // heartbeat every 60 seconds until ClearActivity()

Rean->OnEvent.AddDynamic(this, &AMyHUD::OnReanEvent);
Rean->SendInvite(FriendId, LobbyId, TEXT("Join me!"), OnSent);
Rean->RespondToInvite(InviteId, true, OnJoin); // successful callback's Error string contains the join secret
```

## API summary

| API | Description |
| --- | --- |
| `SignInWithLauncher` | Exchanges the `-ReanAuthCode` launcher argument. |
| `SignInWithDevice` | Starts a device authorization flow and returns a code/verification URL. |
| `RestoreSession` / `SignInWithRefreshToken` | Restores a saved session or exchanges a supplied refresh token. |
| `SignOut` | Clears presence, revokes the token, and clears local session state. |
| `GetFriends` | Retrieves friends and presence. |
| `SetActivity` / `ClearActivity` | Sets rich presence and refreshes it every 60 seconds. |
| `GetInvites`, `SendInvite`, `RespondToInvite` | Lists and manages game invites. |
| `OnEvent` | Broadcasts polled service events at `EventPollSeconds`. |
| `OnSessionChanged` | Broadcasts sign-in/sign-out and refresh-token rotation. |

## Service contract used by this preview

Requests are made relative to `ApiBaseUrl`. The current client expects JSON routes `/oauth/token/launcher`, `/oauth/device/code`, `/oauth/device/token`, `/oauth/token/refresh`, `/oauth/revoke`, `/v1/friends`, `/v1/presence`, `/v1/invites`, and `/v1/events`. Configure the base URL to the API host and ensure the deployment implements these route/payload shapes; route naming and response fields are isolated in `ReanSubsystem.cpp` if the canonical REAN API differs. All calls are asynchronous and bearer tokens are sent only for authenticated requests.
