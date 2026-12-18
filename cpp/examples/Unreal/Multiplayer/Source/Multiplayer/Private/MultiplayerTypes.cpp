#include "MultiplayerTypes.h"

namespace MichitaiMultiplayer
{
	static int32 HexNibbleValue(TCHAR C)
	{
		if (C >= '0' && C <= '9') return C - '0';
		if (C >= 'a' && C <= 'f') return 10 + C - 'a';
		if (C >= 'A' && C <= 'F') return 10 + C - 'A';
		return 0;
	}

	FString NewV4Guid()
	{
		// FGuid::NewGuid() relies on the platform source (CoCreateGuid on
		// Windows), which does not guarantee RFC-4122 v4 version/variant bits.
		// Force them after formatting — positions 14 (version) and 19 (variant)
		// in the canonical hyphenated layout.
		FString Guid = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
		if (Guid.Len() == 36)
		{
			Guid[14] = '4';
			const int32 Variant = 0x8 | (HexNibbleValue(Guid[19]) & 0x3);
			Guid[19] = Variant < 10 ? TCHAR('0' + Variant) : TCHAR('a' + Variant - 10);
		}
		return Guid;
	}

	bool IsValidV4Guid(const FString& Value)
	{
		if (Value.Len() != 36) return false;
		for (int32 i = 0; i < 36; ++i)
		{
			const TCHAR C = Value[i];
			if (i == 8 || i == 13 || i == 18 || i == 23)
			{
				if (C != '-') return false;
				continue;
			}
			if (!((C >= '0' && C <= '9') || (C >= 'a' && C <= 'f'))) return false;
		}
		return Value[14] == '4' && (Value[19] == '8' || Value[19] == '9' || Value[19] == 'a' || Value[19] == 'b');
	}

	FString FormatUtcTimestamp(const FDateTime& Timestamp)
	{
		return Timestamp.ToString(TEXT("%Y-%m-%dT%H:%M:%SZ"));
	}

	const TCHAR* AnalyticsEventWireName(EMultiplayerEventName Name)
	{
		switch (Name)
		{
		case EMultiplayerEventName::SessionStarted: return TEXT("session_started");
		case EMultiplayerEventName::SessionEnded: return TEXT("session_ended");
		case EMultiplayerEventName::TutorialStarted: return TEXT("tutorial_started");
		case EMultiplayerEventName::TutorialCompleted: return TEXT("tutorial_completed");
		case EMultiplayerEventName::LevelStarted: return TEXT("level_started");
		case EMultiplayerEventName::LevelCompleted: return TEXT("level_completed");
		case EMultiplayerEventName::RoomJoined: return TEXT("room_joined");
		case EMultiplayerEventName::RoomLeft: return TEXT("room_left");
		case EMultiplayerEventName::MatchStarted: return TEXT("match_started");
		case EMultiplayerEventName::MatchEnded: return TEXT("match_ended");
		default: return TEXT("session_started");
		}
	}
}

FString UMultiplayerLibrary::NewV4Guid()
{
	return MichitaiMultiplayer::NewV4Guid();
}

bool UMultiplayerLibrary::IsValidGuid(const FString& Value)
{
	return MichitaiMultiplayer::IsValidV4Guid(Value);
}

FMultiplayerAnalyticsEvent UMultiplayerLibrary::MakeAnalyticsEvent(EMultiplayerEventName Name, const FString& SessionId)
{
	FMultiplayerAnalyticsEvent Event;
	Event.Name = Name;
	Event.SessionId = SessionId;
	Event.EventId = MichitaiMultiplayer::NewV4Guid();
	Event.OccurredAt = FDateTime::UtcNow();
	return Event;
}
