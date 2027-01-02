"""Player management: registration, authentication, data, and banning."""

from __future__ import annotations

from typing import Any, Optional, Type, TypeVar

from ...api_response import SuccessResponse
from ...client import Client
from ...operations import resolve_operation_id
from .enums import BanTime
from .models import (
    PlayerAuthResponse,
    PlayerBanResponse,
    PlayerDataResponse,
    PlayerDeleteResponse,
    PlayerHeartbeatResponse,
    PlayerLogoutResponse,
    PlayerRegisterResponse,
    PlayerRenameResponse,
    PlayerRotateResponse,
    PlayerRestoreResponse,
    PlayerUnbanResponse,
)

T = TypeVar("T")

# Endpoints
GAME_PLAYERS_REGISTER = "core/game_players.php/register"
GAME_PLAYERS_LOGIN = "core/game_players.php/login"
GAME_PLAYERS_HEARTBEAT = "core/game_players.php/heartbeat"
GAME_PLAYERS_LOGOUT = "core/game_players.php/logout"
GAME_PLAYERS_RENAME = "core/game_players.php/rename"
GAME_PLAYERS_ROTATE = "core/game_players.php/rotate"
GAME_PLAYERS_DELETE = "core/game_players.php/delete"
GAME_PLAYERS_RESTORE = "core/game_players.php/restore"
GAME_PLAYERS_BAN = "core/game_players.php/ban"
GAME_PLAYERS_UNBAN = "core/game_players.php/unban"
GAME_DATA_PLAYER_GET = "core/game_data.php/player/get"
GAME_DATA_PLAYER_UPDATE = "core/game_data.php/player/update"


class Players:
    """Player registration, authentication, data management and admin ops."""

    def __init__(self, client: Client) -> None:
        self._client = client

    def register(
        self,
        name: str,
        player_data: Any = None,
        operation_id: Optional[str] = None,
    ) -> PlayerRegisterResponse:
        """Register a new player with the game.

        :param name: The player's display name.
        :param player_data: Optional initial player data (dict or dataclass).
        :param operation_id: Exactly-once operation key — reuse one stable ID
            across your own retries of the same logical registration and the
            server replays the committed outcome. 32-64 chars ``[A-Za-z0-9_-]``;
            treat it as a replay capability and keep it out of logs. A fresh
            random ID is generated per call when omitted.
        :returns: Response with ``player_id`` and ``private_key`` (player token).
        """
        return self._client.send(
            "POST",
            self._client.url(GAME_PLAYERS_REGISTER),
            {"player_name": name, "player_data": player_data, "operation_id": resolve_operation_id(operation_id)},
            PlayerRegisterResponse,
        )

    def register_steam(
        self,
        steam_ticket: str,
        steam_identity: Optional[str] = None,
        name: Optional[str] = None,
        player_data: Any = None,
        player_token: Optional[str] = None,
        restore: bool = False,
        operation_id: Optional[str] = None,
    ) -> PlayerRegisterResponse:
        """Register or log in a player via a Steam auth ticket.

        Requires the project to enable Steam accounts in the API cabinet.
        The ticket comes from ``ISteamUser::GetAuthTicketForWebApi``,
        hex-encoded, and is single-use — request a fresh one for every login.
        The same call creates the account on first use and logs the player in
        afterwards, so the account survives reinstalls via the SteamID.

        Ticket minting is out of scope for this SDK (server-side tooling
        and tests); game clients should use the built-in Steam helpers in
        the unity/.NET/C++ SDKs or a Python Steamworks binding.

        :param steam_ticket: Hex-encoded ticket from GetAuthTicketForWebApi.
        :param steam_identity: Identity string passed to GetAuthTicketForWebApi
            (omit if none was used).
        :param name: Optional display name; the server generates one from the
            SteamID when omitted.
        :param player_data: Optional initial player data (dict or dataclass).
        :param player_token: Optional existing player token; sent alongside
            the ticket the server links the verified SteamID to that account
            (``account="linked"``) instead of creating a second one.
        :param restore: Explicit user consent to cancel a pending account
            deletion. Pass true only after the player confirms a restore
            prompt; the fresh provider ticket proves identity even after a
            reinstall. Never set automatically.
        :returns: Response with ``player_id``, ``private_key`` and ``steam_id``.
        """
        return self._client.send(
            "POST",
            self._client.url(GAME_PLAYERS_REGISTER),
            {
                "steam_ticket": steam_ticket,
                "steam_identity": steam_identity,
                "player_name": name,
                "player_data": player_data,
                "restore": restore,
                "operation_id": resolve_operation_id(operation_id),
            },
            PlayerRegisterResponse,
            player_token=player_token,
        )

    def register_google(
        self,
        google_auth_code: str,
        google_integrity_token: Optional[str] = None,
        name: Optional[str] = None,
        player_data: Any = None,
        player_token: Optional[str] = None,
        restore: bool = False,
        operation_id: Optional[str] = None,
    ) -> PlayerRegisterResponse:
        """Register or log in a player via a Google Play server auth code.

        Requires the project to enable Google Play accounts in the API
        cabinet. The code comes from
        ``GamesSignInClient.requestServerSideAccess`` (minted for the
        project's OAuth web credential) and is single-use — request a fresh
        one for every login. The same call creates the account on first use
        and logs the player in afterwards, so the account survives
        reinstalls via the Play Games player_id.

        :param google_auth_code: Server auth code from
            requestServerSideAccess.
        :param google_integrity_token: Play Integrity token — required when
            the project enables the ownership check
            (``appLicensingVerdict=LICENSED``).
        :param name: Optional display name; the server generates one from the
            player_id when omitted.
        :param player_data: Optional initial player data (dict or dataclass).
        :param player_token: Optional existing player token; sent alongside
            the code the server links the verified player_id to that account
            (``account="linked"``) instead of creating a second one.
        :param restore: Explicit user consent to cancel a pending account
            deletion. Pass true only after the player confirms a restore
            prompt; the fresh provider credential proves identity even after
            a reinstall. Never set automatically.
        :returns: Response with ``player_id``, ``private_key`` and
            ``google_player_id``.
        """
        return self._client.send(
            "POST",
            self._client.url(GAME_PLAYERS_REGISTER),
            {
                "google_auth_code": google_auth_code,
                "google_integrity_token": google_integrity_token,
                "player_name": name,
                "player_data": player_data,
                "restore": restore,
                "operation_id": resolve_operation_id(operation_id),
            },
            PlayerRegisterResponse,
            player_token=player_token,
        )

    def authenticate(
        self,
        player_token: str,
        data_cls: Optional[Type[T]] = None,
    ) -> PlayerAuthResponse:
        """Authenticate a player using their private token.

        :param player_token: The player's private authentication token.
        :param data_cls: Optional dataclass type to deserialize ``player_data`` into.
        """
        response = self._client.send(
            "PUT",
            self._client.url(GAME_PLAYERS_LOGIN),
            None,
            PlayerAuthResponse,
            player_token=player_token
        )
        if data_cls is not None and response.player is not None:
            response.player.player_data = _convert_data(
                response.player.player_data, data_cls
            )
        return response

    def heartbeat(self, player_token: str) -> PlayerHeartbeatResponse:
        """Send a heartbeat to maintain the player's online status."""
        return self._client.send(
            "POST",
            self._client.url(GAME_PLAYERS_HEARTBEAT),
            None,
            PlayerHeartbeatResponse,
            player_token=player_token
        )

    def logout(self, player_token: str) -> PlayerLogoutResponse:
        """Log out a player from the game."""
        return self._client.send(
            "POST",
            self._client.url(GAME_PLAYERS_LOGOUT),
            None,
            PlayerLogoutResponse,
            player_token=player_token
        )

    def rename(self, player_token: str, new_name: str) -> PlayerRenameResponse:
        """Rename a player (new name must be 2-50 characters)."""
        return self._client.send(
            "PUT",
            self._client.url(GAME_PLAYERS_RENAME),
            {"new_name": new_name},
            PlayerRenameResponse,
            player_token=player_token
        )

    def rotate(self, player_token: str) -> PlayerRotateResponse:
        """Rotate the player's private key.

        The current token authenticates the request and is invalidated;
        persist ``response.private_key`` as the new token.
        """
        return self._client.send(
            "POST",
            self._client.url(GAME_PLAYERS_ROTATE),
            None,
            PlayerRotateResponse,
            player_token=player_token
        )

    def delete_account(self, player_token: str) -> PlayerDeleteResponse:
        """Schedule deletion of the player's own account.

        Store/data-rights compliance endpoint: authenticated by the current
        token only — banned players can still delete their account. The
        account freezes immediately and is permanently purged after the grace
        window unless restored. Keep the credential during the window so the
        player can restore; provider-linked accounts can also restore through
        a fresh provider sign-in with the explicit restore flag after a reinstall.
        """
        return self._client.send(
            "DELETE",
            self._client.url(GAME_PLAYERS_DELETE),
            None,
            PlayerDeleteResponse,
            player_token=player_token
        )

    def restore_account(self, player_token: str) -> PlayerRestoreResponse:
        """Cancel a pending account deletion inside the grace window.

        Authenticated by the player token — always a deliberate user action,
        never automatic, so background logins and heartbeats cannot silently
        undo a deletion the player actually wants.
        """
        return self._client.send(
            "POST",
            self._client.url(GAME_PLAYERS_RESTORE),
            None,
            PlayerRestoreResponse,
            player_token=player_token
        )

    def ban(
        self,
        player_id: int,
        ban_duration: BanTime,
        ban_reason: Optional[str] = None,
    ) -> PlayerBanResponse:
        """Ban a player. Requires the private API token.

        :param player_id: The ID of the player to ban.
        :param ban_duration: Duration of the ban.
        :param ban_reason: Optional reason for the ban.
        """
        return self._client.send(
            "POST",
            self._client.url(GAME_PLAYERS_BAN),
            {
                "player_id": player_id,
                "ban_duration": ban_duration.value,
                "ban_reason": ban_reason,
            },
            PlayerBanResponse,
            use_private_token=True
        )

    def unban(self, player_id: int) -> PlayerUnbanResponse:
        """Unban a previously banned player. Requires the private API token."""
        return self._client.send(
            "POST",
            self._client.url(GAME_PLAYERS_UNBAN),
            {"player_id": player_id},
            PlayerUnbanResponse,
            use_private_token=True
        )

    def get_data(
        self,
        player_token: str,
        data_cls: Optional[Type[T]] = None,
    ) -> PlayerDataResponse:
        """Retrieve a player's custom data.

        :param data_cls: Optional dataclass type to deserialize ``data`` into.
        """
        response = self._client.send(
            "GET",
            self._client.url(GAME_DATA_PLAYER_GET),
            None,
            PlayerDataResponse,
            player_token=player_token
        )
        if data_cls is not None and response.data is not None:
            response.data = _convert_data(response.data, data_cls)
        return response

    def update_data(self, player_token: str, data: Any) -> SuccessResponse:
        """Replace a player's custom data with the provided object."""
        return self._client.send(
            "PUT",
            self._client.url(GAME_DATA_PLAYER_UPDATE),
            data,
            SuccessResponse,
            player_token=player_token
        )


def _convert_data(value: Any, data_cls: Type[T]) -> Any:
    from ..._serialization import from_dict
    import dataclasses

    if dataclasses.is_dataclass(data_cls) and isinstance(value, dict):
        return from_dict(data_cls, value)
    return value
