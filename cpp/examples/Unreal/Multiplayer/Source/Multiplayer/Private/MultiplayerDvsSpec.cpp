// DVS local replay golden-vector verification. Loads the frozen v1 fixture
// (tests/Dvs/v1.json in the multiplayer-api repository — the same file the
// .NET harness verifies against) when the editor is launched with
// -MULTIPLAYERDVSV1=<path>, and replays every pinned behavior: canonical
// encoding, SplitMix64 draws, recorder output in both arrival orders, two
// independent replays, the changed-input case and the rejection fixtures.
// Parity means byte-identical digests, not similar ones. Compiled out of
// shipping builds.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "MultiplayerDvs.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Containers/StringConv.h"

BEGIN_DEFINE_SPEC(FMultiplayerDvsSpec, "Michitai.Multiplayer.Dvs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
END_DEFINE_SPEC(FMultiplayerDvsSpec)

namespace
{
	TArray<uint8> IntBytes(int32 Value)
	{
		FMultiplayerDvsCanonicalWriter Writer;
		Writer.WriteInt32(Value);
		return Writer.GetBytes();
	}

	FString BytesToHex(const TArray<uint8>& Bytes)
	{
		static const TCHAR* Digits = TEXT("0123456789abcdef");
		FString Out;
		for (const uint8 Byte : Bytes)
		{
			Out.AppendChar(Digits[(Byte >> 4) & 0xf]);
			Out.AppendChar(Digits[Byte & 0xf]);
		}
		return Out;
	}

	/** Replicates the .NET harness recording fixture. */
	bool RecordFixture(bool bChanged, bool bReverse, TArray<uint8>& OutTranscript, MichitaiDvs::FDvsError& OutError)
	{
		MichitaiDvs::FDvsRecorder Recorder(TEXT("game"), TEXT("match"), TEXT("sample.score"), 1,
			IntBytes(7), 0, 5, 2);
		TArray<FMultiplayerDvsCommand> Commands;
		{
			FMultiplayerDvsCommand Bob;
			Bob.Tick = 0; Bob.Sequence = 1; Bob.SenderId = TEXT("bob"); Bob.Type = 2; Bob.Payload = IntBytes(2);
			FMultiplayerDvsCommand Alice3;
			Alice3.Tick = 3; Alice3.Sequence = 0; Alice3.SenderId = TEXT("alice"); Alice3.Type = 1;
			Alice3.Payload = IntBytes(bChanged ? -2 : -3);
			FMultiplayerDvsCommand Alice0;
			Alice0.Tick = 0; Alice0.Sequence = 0; Alice0.SenderId = TEXT("alice"); Alice0.Type = 1; Alice0.Payload = IntBytes(4);
			Commands = { Bob, Alice3, Alice0 };
		}
		if (bReverse)
		{
			for (int32 i = 0, j = Commands.Num() - 1; i < j; i++, j--)
			{
				Commands.Swap(i, j);
			}
		}
		for (const FMultiplayerDvsCommand& Command : Commands)
		{
			if (!Recorder.Record(Command, OutError)) return false;
		}
		FMultiplayerDvsScoreSimulation Simulation;
		return Recorder.Finish(Simulation, OutTranscript, OutError);
	}

	struct FGoldenVectors
	{
		bool bLoaded = false;
		FString Encoding;
		TArray<FString> Rng;
		FString Transcript;
		TArray<FString> Expected;
		TArray<FString> Changed;
	};

	FGoldenVectors LoadGolden()
	{
		FGoldenVectors Out;
		FString Path;
		if (!FParse::Value(FCommandLine::Get(), TEXT("-MULTIPLAYERDVSV1="), Path) || Path.IsEmpty())
		{
			return Out;
		}
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path)) return Out;
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return Out;

		Out.Encoding = Root->GetStringField(TEXT("encoding"));
		for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("rng"))) Out.Rng.Add(Value->AsString());
		Out.Transcript = Root->GetStringField(TEXT("transcript"));
		for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("expected"))) Out.Expected.Add(Value->AsString());
		for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("changed"))) Out.Changed.Add(Value->AsString());
		Out.bLoaded = !Out.Transcript.IsEmpty();
		return Out;
	}

	/** Splice helper matching the python acceptance test edit() primitive. */
	TArray<uint8> EditBytes(const TArray<uint8>& Original, int32 Offset, const TArray<uint8>& Replacement)
	{
		TArray<uint8> Out;
		Out.Append(Original.GetData(), Offset);
		Out.Append(Replacement);
		Out.Append(Original.GetData() + Offset + Replacement.Num(), Original.Num() - Offset - Replacement.Num());
		return Out;
	}

	TArray<uint8> IntegerAt(const TArray<uint8>& Original, int32 Offset, int32 Value)
	{
		TArray<uint8> Out = Original;
		const uint32 Raw = static_cast<uint32>(Value);
		for (int32 i = 0; i < 4; i++) Out[Offset + i] = static_cast<uint8>((Raw >> (8 * i)) & 0xff);
		return Out;
	}
}

void FMultiplayerDvsSpec::Define()
{
	Describe("SHA-256 FIPS 180-4 known answers", [this]()
	{
		It("hashes the empty input and abc canonically", [this]()
		{
			TestEqual("empty input digest", MichitaiDvs::HashHex(TArray<uint8>()),
				TEXT("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
			const FString Abc = FString::Printf(TEXT("%c%c%c"), 'a', 'b', 'c');
			TArray<uint8> Bytes;
			FTCHARToUTF8 Utf(*Abc);
			Bytes.Append(reinterpret_cast<const uint8*>(Utf.Get()), Utf.Length());
			TestEqual("abc digest", MichitaiDvs::HashHex(Bytes),
				TEXT("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
		});
	});

	It("encodes the canonical wire primitives exactly", [this]()
	{
		FGoldenVectors Golden = LoadGolden();
		if (!Golden.bLoaded) return;

		FMultiplayerDvsCanonicalWriter Writer;
		Writer.WriteInt32(-2);
		Writer.WriteUInt64(0x0123456789abcdefULL);
		// "é🎲" — U+00E9 then U+1F3B2, strict UTF-8 without normalization.
		TestTrue("unicode string encodable", Writer.WriteString(TEXT("\u00e9\U0001f3b2")));
		Writer.WriteBytes(TArray<uint8>());
		TestEqual("encoding vector hex", BytesToHex(Writer.GetBytes()), Golden.Encoding);
	});

	It("draws the pinned SplitMix64 sequence", [this]()
	{
		FGoldenVectors Golden = LoadGolden();
		if (!Golden.bLoaded) return;

		FMultiplayerDvsRandom Random(0);
		for (int32 i = 0; i < Golden.Rng.Num(); i++)
		{
			const uint64 Draw = Random.NextUInt64();
			FString Hex = FString::Printf(TEXT("%x%x"), static_cast<uint32>(Draw >> 32), static_cast<uint32>(Draw & 0xffffffff));
			// Manual zero pad: the engine printf has no width-correct uint64 hex.
			const int32 HighLen = FString::Printf(TEXT("%x"), static_cast<uint32>(Draw >> 32)).Len();
			const int32 LowLen = FString::Printf(TEXT("%x"), static_cast<uint32>(Draw & 0xffffffff)).Len();
			Hex = FString::ChrN(8 - HighLen, '0') + FString::Printf(TEXT("%x"), static_cast<uint32>(Draw >> 32))
				+ FString::ChrN(8 - LowLen, '0') + FString::Printf(TEXT("%x"), static_cast<uint32>(Draw & 0xffffffff));
			TestEqual(FString::Printf(TEXT("rng draw %d"), i), Hex, Golden.Rng[i]);
		}
	});

	It("records the golden transcript in both arrival orders", [this]()
	{
		FGoldenVectors Golden = LoadGolden();
		if (!Golden.bLoaded) return;

		for (bool bReverse : { false, true })
		{
			TArray<uint8> Transcript;
			MichitaiDvs::FDvsError Error;
			TestTrue(bReverse ? "reverse order records" : "forward order records",
				RecordFixture(false, bReverse, Transcript, Error));
			TestEqual(bReverse ? "reverse transcript bytes" : "forward transcript bytes",
				BytesToHex(Transcript), Golden.Transcript);
		}
	});

	It("verifies the golden transcript identically in two independent replays", [this]()
	{
		FGoldenVectors Golden = LoadGolden();
		if (!Golden.bLoaded) return;

		const TArray<uint8> Transcript = MichitaiDvs::HexToBytes(Golden.Transcript);
		TestEqual("transcript hex round-trips", BytesToHex(Transcript), Golden.Transcript);

		for (int32 Attempt = 0; Attempt < 2; Attempt++)
		{
			FMultiplayerDvsScoreSimulation Simulation;
			MichitaiDvs::FDvsReplayResult Result;
			MichitaiDvs::FDvsError Error;
			TestTrue("verify accepts the golden transcript", MichitaiDvs::Verify(Transcript, Simulation, Result, Error));
			if (Error.IsError()) continue;

			// The pinned evidence lines: "transcript <hex>", "<ticks> <hex>",
			// "final <hex>", "result <hex>", "score <n>".
			TArray<FString> Actual;
			Actual.Add(TEXT("transcript ") + MichitaiDvs::HashHex(Transcript));
			for (const MichitaiDvs::FDvsCheckpoint& Checkpoint : Result.Checkpoints)
			{
				Actual.Add(FString::Printf(TEXT("%d %s"), Checkpoint.CompletedTicks, *Checkpoint.StateHashHex()));
			}
			Actual.Add(TEXT("final ") + Result.FinalStateHashHex());
			Actual.Add(TEXT("result ") + Result.ResultHashHex());
			FMultiplayerDvsCanonicalReader ResultReader(Result.CanonicalResult);
			Actual.Add(FString::Printf(TEXT("score %d"), ResultReader.ReadInt32()));
			TestEqual("evidence lines match the frozen vectors", FString::Join(Actual, TEXT("\n")), FString::Join(Golden.Expected, TEXT("\n")));
		}
	});

	It("diverges on the changed input exactly as pinned", [this]()
	{
		FGoldenVectors Golden = LoadGolden();
		if (!Golden.bLoaded) return;

		TArray<uint8> Transcript;
		MichitaiDvs::FDvsError RecordError;
		if (!TestTrue("changed fixture records", RecordFixture(true, false, Transcript, RecordError))) return;

		FMultiplayerDvsScoreSimulation Simulation;
		MichitaiDvs::FDvsReplayResult Result;
		MichitaiDvs::FDvsError Error;
		TestTrue("changed transcript verifies against its own claims", MichitaiDvs::Verify(Transcript, Simulation, Result, Error));
		if (Error.IsError()) return;

		TArray<FString> Actual;
		Actual.Add(TEXT("transcript ") + MichitaiDvs::HashHex(Transcript));
		for (const MichitaiDvs::FDvsCheckpoint& Checkpoint : Result.Checkpoints)
		{
			Actual.Add(FString::Printf(TEXT("%d %s"), Checkpoint.CompletedTicks, *Checkpoint.StateHashHex()));
		}
		Actual.Add(TEXT("final ") + Result.FinalStateHashHex());
		Actual.Add(TEXT("result ") + Result.ResultHashHex());
		FMultiplayerDvsCanonicalReader ResultReader(Result.CanonicalResult);
		Actual.Add(FString::Printf(TEXT("score %d"), ResultReader.ReadInt32()));
		TestEqual("changed evidence lines match", FString::Join(Actual, TEXT("\n")), FString::Join(Golden.Changed, TEXT("\n")));
		TestTrue("pre-change checkpoint is unaffected", Actual[1] == Golden.Expected[1]);
		TestTrue("final state diverges", Actual[4] != Golden.Expected[4]);
		TestTrue("result diverges", Actual[5] != Golden.Expected[5]);
	});

	It("rejects invalid transcripts with stable categories", [this]()
	{
		FGoldenVectors Golden = LoadGolden();
		if (!Golden.bLoaded) return;

		const TArray<uint8> Original = MichitaiDvs::HexToBytes(Golden.Transcript);
		auto ExpectReject = [this, &Original](const TCHAR* Name, const TArray<uint8>& Data, MichitaiDvs::EDvsError Category, int32 MismatchTicks = 0)
		{
			FMultiplayerDvsScoreSimulation Simulation;
			MichitaiDvs::FDvsReplayResult Result;
			MichitaiDvs::FDvsError Error;
			const bool bAccepted = MichitaiDvs::Verify(Data, Simulation, Result, Error);
			TestFalse(FString::Printf(TEXT("%s rejected"), Name), bAccepted);
			TestTrue(FString::Printf(TEXT("%s category"), Name), Error.Category == Category);
			if (MismatchTicks > 0)
			{
				TestEqual(FString::Printf(TEXT("%s mismatch tick"), Name), Error.MismatchCompletedTicks, MismatchTicks);
			}
		};

		ExpectReject(TEXT("protocol"), IntegerAt(Original, 0, 2), MichitaiDvs::EDvsError::UnsupportedProtocol);
		ExpectReject(TEXT("malformed UTF-8"), EditBytes(Original, 8, { 0xff }), MichitaiDvs::EDvsError::MalformedUtf8);
		ExpectReject(TEXT("negative length"), IntegerAt(Original, 4, -1), MichitaiDvs::EDvsError::InvalidFieldLength);
		ExpectReject(TEXT("oversized ID"), IntegerAt(Original, 4, 257), MichitaiDvs::EDvsError::InvalidFieldLength);
		ExpectReject(TEXT("simulation ID"), EditBytes(Original, 25, { 0x78 }), MichitaiDvs::EDvsError::IncompatibleSimulation);
		ExpectReject(TEXT("simulation version"), IntegerAt(Original, 37, 2), MichitaiDvs::EDvsError::IncompatibleSimulation);
		ExpectReject(TEXT("command count"), IntegerAt(Original, 65, 100001), MichitaiDvs::EDvsError::InvalidCommandCount);
		ExpectReject(TEXT("duplicate order"), IntegerAt(Original, 102, 0), MichitaiDvs::EDvsError::CommandOrder);
		ExpectReject(TEXT("reversed order"), IntegerAt(Original, 73, 2), MichitaiDvs::EDvsError::CommandOrder);
		ExpectReject(TEXT("out of range tick"), IntegerAt(Original, 125, 5), MichitaiDvs::EDvsError::CommandOrder);
		ExpectReject(TEXT("altered operand"), IntegerAt(Original, 150, -2), MichitaiDvs::EDvsError::StateMismatch, 4);
		ExpectReject(TEXT("checkpoint count"), IntegerAt(Original, 154, 2), MichitaiDvs::EDvsError::InvalidCheckpointCount);
		ExpectReject(TEXT("checkpoint tick"), IntegerAt(Original, 158, 1), MichitaiDvs::EDvsError::InvalidCheckpointTick);
		ExpectReject(TEXT("checkpoint hash"), EditBytes(Original, 166, { 0xff }), MichitaiDvs::EDvsError::StateMismatch, 2);
		{
			TArray<uint8> ClaimedResult = IntegerAt(Original, Original.Num() - 4, 29);
			ExpectReject(TEXT("claimed result"), ClaimedResult, MichitaiDvs::EDvsError::ResultMismatch);
		}
		{
			TArray<uint8> Truncated = Original;
			Truncated.RemoveAt(Truncated.Num() - 1);
			ExpectReject(TEXT("truncated"), Truncated, MichitaiDvs::EDvsError::InvalidFieldLength);
		}
		{
			TArray<uint8> Trailing = Original;
			Trailing.Add(0x00);
			ExpectReject(TEXT("trailing"), Trailing, MichitaiDvs::EDvsError::TrailingBytes);
		}
	});

	It("rejects out-of-horizon commands at record time", [this]()
	{
		MichitaiDvs::FDvsRecorder Recorder(TEXT("game"), TEXT("match"), TEXT("sample.score"), 1,
			IntBytes(7), 0, 5, 2);
		MichitaiDvs::FDvsError Error;
		FMultiplayerDvsCommand Late;
		Late.Tick = 5; Late.Sequence = 0; Late.SenderId = TEXT("alice"); Late.Type = 1; Late.Payload = IntBytes(1);
		TestFalse("tick beyond horizon rejected", Recorder.Record(Late, Error));

		FMultiplayerDvsCommand A;
		A.Tick = 0; A.Sequence = 0; A.SenderId = TEXT("alice"); A.Type = 1; A.Payload = IntBytes(1);
		TestTrue("first position accepted", Recorder.Record(A, Error));
		FMultiplayerDvsCommand Duplicate = A;
		TestFalse("duplicate position rejected", Recorder.Record(Duplicate, Error));
		TestTrue("duplicate category", Error.Category == MichitaiDvs::EDvsError::DuplicateCommand);
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
