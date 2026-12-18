// Deterministic verification machinery. Ported from the Unity SDK's Dvs
// namespace; behavior is pinned by tests/Dvs/v1.json golden vectors, which the
// automation spec replays end to end. Nothing here may depend on platform,
// locale, floating point or iteration order of unordered containers.

#include "MultiplayerDvs.h"


namespace
{
	// SHA-256 straight from FIPS 180-4. Self-contained on purpose: the engine's
	// platform SHA-256 entry point is an asserting stub in some launcher builds,
	// and deterministic verification cannot depend on platform crypto anyway.
	// Correctness is pinned by the golden vectors and the FIPS known answers in
	// the automation spec.
	namespace Sha256
	{
		inline constexpr uint32 K[64] = {
			0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
			0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
			0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
			0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
			0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
			0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
			0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
			0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
		};

		inline uint32 Rotr(uint32 x, int n) { return (x >> n) | (x << (32 - n)); }

		void Compress(uint32 State[8], const uint8* Block)
		{
			uint32 W[64];
			for (int i = 0; i < 16; i++)
			{
				W[i] = (static_cast<uint32>(Block[i * 4]) << 24) | (static_cast<uint32>(Block[i * 4 + 1]) << 16)
					| (static_cast<uint32>(Block[i * 4 + 2]) << 8) | static_cast<uint32>(Block[i * 4 + 3]);
			}
			for (int i = 16; i < 64; i++)
			{
				const uint32 s0 = Rotr(W[i - 15], 7) ^ Rotr(W[i - 15], 18) ^ (W[i - 15] >> 3);
				const uint32 s1 = Rotr(W[i - 2], 17) ^ Rotr(W[i - 2], 19) ^ (W[i - 2] >> 10);
				W[i] = W[i - 16] + s0 + W[i - 7] + s1;
			}
			uint32 a = State[0], b = State[1], c = State[2], d = State[3];
			uint32 e = State[4], f = State[5], g = State[6], h = State[7];
			for (int i = 0; i < 64; i++)
			{
				const uint32 S1 = Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25);
				const uint32 ch = (e & f) ^ (~e & g);
				const uint32 temp1 = h + S1 + ch + K[i] + W[i];
				const uint32 S0 = Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22);
				const uint32 maj = (a & b) ^ (a & c) ^ (b & c);
				const uint32 temp2 = S0 + maj;
				h = g; g = f; f = e; e = d + temp1;
				d = c; c = b; b = a; a = temp1 + temp2;
			}
			State[0] += a; State[1] += b; State[2] += c; State[3] += d;
			State[4] += e; State[5] += f; State[6] += g; State[7] += h;
		}

		void Hash(const uint8* Data, int64 Length, uint8 Out[32])
		{
			uint32 State[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
			int64 Offset = 0;
			while (Offset + 64 <= Length)
			{
				Compress(State, Data + Offset);
				Offset += 64;
			}
			uint8 Tail[128] = {};
			const int64 Remaining = Length - Offset;
			if (Remaining > 0)
			{
				FMemory::Memcpy(Tail, Data + Offset, Remaining);
			}
			Tail[Remaining] = 0x80;
			const int64 BitLength = Length * 8;
			const int32 TailBlocks = Remaining >= 56 ? 2 : 1;
			for (int i = 0; i < 8; i++)
			{
				Tail[TailBlocks * 64 - 1 - i] = static_cast<uint8>((BitLength >> (8 * i)) & 0xff);
			}
			for (int32 Block = 0; Block < TailBlocks; Block++)
			{
				Compress(State, Tail + Block * 64);
			}
			for (int i = 0; i < 8; i++)
			{
				for (int j = 0; j < 4; j++)
				{
					Out[i * 4 + j] = static_cast<uint8>((State[i] >> (24 - 8 * j)) & 0xff);
				}
			}
		}
	}
}

// ---------------------------------------------------------------- canonical writer

void FMultiplayerDvsCanonicalWriter::WriteInt32(int32 Value)
{
	const uint32 Raw = static_cast<uint32>(Value);
	for (int i = 0; i < 4; i++) Bytes.Add(static_cast<uint8>((Raw >> (8 * i)) & 0xff));
}

void FMultiplayerDvsCanonicalWriter::WriteUInt64(uint64 Value)
{
	for (int i = 0; i < 8; i++) Bytes.Add(static_cast<uint8>((Value >> (8 * i)) & 0xff));
}

void FMultiplayerDvsCanonicalWriter::WriteBytes(const TArray<uint8>& Value)
{
	WriteInt32(Value.Num());
	Bytes.Append(Value);
}

bool FMultiplayerDvsCanonicalWriter::WriteString(const FString& Value)
{
	TArray<uint8> Encoded;
	const TCHAR* Data = *Value;
	const int32 Len = Value.Len();
	for (int32 i = 0; i < Len; i++)
	{
		uint32 CodePoint;
		const uint32 Unit = static_cast<uint32>(Data[i]);
		if (Unit >= 0xd800 && Unit <= 0xdbff)
		{
			if (i + 1 >= Len) return false;
			const uint32 Low = static_cast<uint32>(Data[i + 1]);
			if (Low < 0xdc00 || Low > 0xdfff) return false;
			CodePoint = 0x10000 + ((Unit - 0xd800) << 10) + (Low - 0xdc00);
			i++;
		}
		else if (Unit >= 0xdc00 && Unit <= 0xdfff)
		{
			return false; // unpaired low surrogate
		}
		else
		{
			CodePoint = Unit;
		}

		if (CodePoint < 0x80)
		{
			Encoded.Add(static_cast<uint8>(CodePoint));
		}
		else if (CodePoint < 0x800)
		{
			Encoded.Add(static_cast<uint8>(0xc0 | (CodePoint >> 6)));
			Encoded.Add(static_cast<uint8>(0x80 | (CodePoint & 0x3f)));
		}
		else if (CodePoint < 0x10000)
		{
			Encoded.Add(static_cast<uint8>(0xe0 | (CodePoint >> 12)));
			Encoded.Add(static_cast<uint8>(0x80 | ((CodePoint >> 6) & 0x3f)));
			Encoded.Add(static_cast<uint8>(0x80 | (CodePoint & 0x3f)));
		}
		else
		{
			Encoded.Add(static_cast<uint8>(0xf0 | (CodePoint >> 18)));
			Encoded.Add(static_cast<uint8>(0x80 | ((CodePoint >> 12) & 0x3f)));
			Encoded.Add(static_cast<uint8>(0x80 | ((CodePoint >> 6) & 0x3f)));
			Encoded.Add(static_cast<uint8>(0x80 | (CodePoint & 0x3f)));
		}
	}
	WriteBytes(Encoded);
	return true;
}

void FMultiplayerDvsCanonicalWriter::WriteRaw(const TArray<uint8>& Value)
{
	Bytes.Append(Value);
}

// ---------------------------------------------------------------- canonical reader

int32 FMultiplayerDvsCanonicalReader::ReadInt32()
{
	if (HasError()) return 0;
	if (Position + 4 > Bytes.Num())
	{
		Fail(MichitaiDvs::EDvsError::InvalidFieldLength);
		return 0;
	}
	uint32 Raw = 0;
	for (int i = 0; i < 4; i++) Raw |= static_cast<uint32>(Bytes[Position + i]) << (8 * i);
	Position += 4;
	return static_cast<int32>(Raw);
}

uint64 FMultiplayerDvsCanonicalReader::ReadUInt64()
{
	if (HasError()) return 0;
	if (Position + 8 > Bytes.Num())
	{
		Fail(MichitaiDvs::EDvsError::InvalidFieldLength);
		return 0;
	}
	uint64 Raw = 0;
	for (int i = 0; i < 8; i++) Raw |= static_cast<uint64>(Bytes[Position + i]) << (8 * i);
	Position += 8;
	return Raw;
}

TArray<uint8> FMultiplayerDvsCanonicalReader::ReadBytes(int32 MaxLength)
{
	TArray<uint8> Out;
	if (HasError()) return Out;
	const int32 Length = ReadInt32();
	if (HasError()) return Out;
	if (Length < 0 || Length > MaxLength || static_cast<int64>(Length) > Bytes.Num() - Position)
	{
		Fail(MichitaiDvs::EDvsError::InvalidFieldLength);
		return Out;
	}
	Out.Append(Bytes.GetData() + Position, Length);
	Position += Length;
	return Out;
}

FString FMultiplayerDvsCanonicalReader::ReadString(int32 MaxBytes)
{
	const TArray<uint8> Encoded = ReadBytes(MaxBytes);
	if (HasError()) return FString();

	// Strict UTF-8 decoding: reject overlong forms, surrogate halves, values
	// above U+10FFFF and truncated sequences — the .NET strict decoder throws
	// on exactly these and parity requires rejection here too.
	FString Out;
	int32 i = 0;
	const int32 n = Encoded.Num();
	auto Continuation = [&](int32 Index) -> int32
	{
		if (Index >= n) return -1;
		const uint8 b = Encoded[Index];
		return (b & 0xc0) == 0x80 ? (b & 0x3f) : -1;
	};
	while (i < n)
	{
		const uint8 b0 = Encoded[i];
		uint32 CodePoint = 0;
		int32 Length = 0;
		if (b0 < 0x80) { CodePoint = b0; Length = 1; }
		else if ((b0 & 0xe0) == 0xc0) { CodePoint = b0 & 0x1f; Length = 2; }
		else if ((b0 & 0xf0) == 0xe0) { CodePoint = b0 & 0x0f; Length = 3; }
		else if ((b0 & 0xf8) == 0xf0) { CodePoint = b0 & 0x07; Length = 4; }
		else { Fail(MichitaiDvs::EDvsError::MalformedUtf8); return FString(); }

		if (i + Length > n) { Fail(MichitaiDvs::EDvsError::MalformedUtf8); return FString(); }
		for (int32 k = 1; k < Length; k++)
		{
			const int32 Cont = Continuation(i + k);
			if (Cont < 0) { Fail(MichitaiDvs::EDvsError::MalformedUtf8); return FString(); }
			CodePoint = (CodePoint << 6) | static_cast<uint32>(Cont);
		}

		const bool Overlong = (Length == 2 && CodePoint < 0x80) || (Length == 3 && CodePoint < 0x800) || (Length == 4 && CodePoint < 0x10000);
		if (Overlong || (CodePoint >= 0xd800 && CodePoint <= 0xdfff) || CodePoint > 0x10ffff)
		{
			Fail(MichitaiDvs::EDvsError::MalformedUtf8);
			return FString();
		}

		if (CodePoint < 0x10000)
		{
			Out.AppendChar(static_cast<TCHAR>(CodePoint));
		}
		else
		{
			const uint32 Adjusted = CodePoint - 0x10000;
			Out.AppendChar(static_cast<TCHAR>(0xd800 + (Adjusted >> 10)));
			Out.AppendChar(static_cast<TCHAR>(0xdc00 + (Adjusted & 0x3ff)));
		}
		i += Length;
	}
	return Out;
}

void FMultiplayerDvsCanonicalReader::RequireEnd()
{
	if (!HasError() && Position != Bytes.Num())
	{
		Fail(MichitaiDvs::EDvsError::TrailingBytes);
	}
}

// ---------------------------------------------------------------- hashing and hex

namespace MichitaiDvs
{
	TArray<uint8> HashBytes(const TArray<uint8>& Bytes)
	{
		TArray<uint8> Out;
		Out.SetNumUninitialized(HashBytes32);
		Sha256::Hash(Bytes.GetData(), Bytes.Num(), Out.GetData());
		return Out;
	}

	static FString ToHex(const uint8* Data, int32 Count)
	{
		static const TCHAR* Digits = TEXT("0123456789abcdef");
		FString Out;
		Out.Reserve(Count * 2);
		for (int32 i = 0; i < Count; i++)
		{
			Out.AppendChar(Digits[(Data[i] >> 4) & 0xf]);
			Out.AppendChar(Digits[Data[i] & 0xf]);
		}
		return Out;
	}

	FString HashHex(const TArray<uint8>& Bytes)
	{
		return ToHex(HashBytes(Bytes).GetData(), HashBytes32);
	}

	TArray<uint8> HexToBytes(const FString& Hex)
	{
		TArray<uint8> Out;
		auto Nibble = [](TCHAR c) -> int32
		{
			if (c >= '0' && c <= '9') return c - '0';
			if (c >= 'a' && c <= 'f') return c - 'a' + 10;
			if (c >= 'A' && c <= 'F') return c - 'A' + 10;
			return -1;
		};
		const int32 Len = Hex.Len();
		for (int32 i = 0; i + 1 < Len; i += 2)
		{
			const int32 Hi = Nibble(Hex[i]);
			const int32 Lo = Nibble(Hex[i + 1]);
			if (Hi < 0 || Lo < 0) break;
			Out.Add(static_cast<uint8>((Hi << 4) | Lo));
		}
		return Out;
	}
}

// ---------------------------------------------------------------- command

int64 FMultiplayerDvsCommand::ByteLength() const
{
	// tick, sequence, sender length prefix, type, payload length prefix: 5 i32s
	int64 Utf8Len = 0;
	const TCHAR* Data = *SenderId;
	const int32 Len = SenderId.Len();
	for (int32 i = 0; i < Len; i++)
	{
		const uint32 Unit = static_cast<uint32>(Data[i]);
		uint32 CodePoint = Unit;
		if (Unit >= 0xd800 && Unit <= 0xdbff && i + 1 < Len)
		{
			const uint32 Low = static_cast<uint32>(Data[i + 1]);
			if (Low >= 0xdc00 && Low <= 0xdfff) { CodePoint = 0x10000 + ((Unit - 0xd800) << 10) + (Low - 0xdc00); i++; }
		}
		Utf8Len += CodePoint < 0x80 ? 1 : CodePoint < 0x800 ? 2 : CodePoint < 0x10000 ? 3 : 4;
	}
	return 5LL * sizeof(int32) + Utf8Len + Payload.Num();
}

void FMultiplayerDvsCommand::Write(FMultiplayerDvsCanonicalWriter& Writer) const
{
	Writer.WriteInt32(Tick);
	Writer.WriteInt32(Sequence);
	Writer.WriteString(SenderId);
	Writer.WriteInt32(Type);
	Writer.WriteBytes(Payload);
}

// ---------------------------------------------------------------- checkpoints and results

namespace MichitaiDvs
{
	FString FDvsCheckpoint::StateHashHex() const
	{
		return ToHex(Digest.GetData(), Digest.Num());
	}

	FString FDvsReplayResult::FinalStateHashHex() const
	{
		return Checkpoints.Num() > 0 ? Checkpoints.Last().StateHashHex() : FString();
	}

	FString FDvsReplayResult::ResultHashHex() const
	{
		return HashHex(CanonicalResult);
	}

	static bool ValidIdentifier(const FString& Value)
	{
		if (Value.IsEmpty()) return false;
		FMultiplayerDvsCanonicalWriter Probe;
		if (!Probe.WriteString(Value)) return false;
		// WriteString length-prefixes the blob; the raw payload is Len - 4.
		return Probe.Length() - 4 <= static_cast<int64>(MaxIdBytes);
	}

	bool CheckSchedule(int32 Version, int32 Ticks, int32 Interval, int32& OutCount, FDvsError& OutError)
	{
		if (Version < 1 || Ticks < 0 || Ticks > MaxTicks || Interval < 1)
		{
			OutError.Category = EDvsError::InvalidSchedule;
			OutError.Message = TEXT("Invalid simulation version or tick schedule.");
			return false;
		}
		OutCount = Ticks == 0 ? 1 : 1 + (Ticks - 1) / Interval;
		if (OutCount > MaxCheckpoints)
		{
			OutError.Category = EDvsError::InvalidSchedule;
			OutError.Message = TEXT("Checkpoint budget exceeded.");
			return false;
		}
		return true;
	}
}

// ---------------------------------------------------------------- recorder

namespace MichitaiDvs
{
	FDvsRecorder::FDvsRecorder(const FString& InGameId, const FString& InMatchId, const FString& InSimulationId,
		int32 InSimulationVersion, const TArray<uint8>& InInitialState, uint64 InSeed, int32 InTicks, int32 InCheckpointInterval)
		: GameId(InGameId)
		, MatchId(InMatchId)
		, SimulationId(InSimulationId)
		, SimulationVersion(InSimulationVersion)
		, InitialState(InInitialState)
		, Seed(InSeed)
		, Ticks(InTicks)
		, Interval(InCheckpointInterval)
	{
		int32 CheckpointCount = 0;
		FDvsError ScheduleError;
		CheckSchedule(InSimulationVersion, InTicks, InCheckpointInterval, CheckpointCount, ScheduleError);
		EvidenceOverhead = 2LL * sizeof(int32) + static_cast<int64>(CheckpointCount) * (2LL * sizeof(int32) + HashBytes32);

		FMultiplayerDvsCanonicalWriter Writer;
		Writer.WriteInt32(ProtocolVersion);
		Writer.WriteString(InGameId);
		Writer.WriteString(InMatchId);
		Writer.WriteString(SimulationId);
		Writer.WriteInt32(SimulationVersion);
		Writer.WriteBytes(InitialState);
		Writer.WriteUInt64(Seed);
		Writer.WriteInt32(Ticks);
		Writer.WriteInt32(Interval);
		Header = Writer.GetBytes();
		InputBytes = Header.Num() + sizeof(int32);
	}

	bool FDvsRecorder::Record(const FMultiplayerDvsCommand& Command, FDvsError& OutError)
	{
		if (Command.Tick < 0 || Command.Tick >= Ticks || Command.Sequence < 0 || Command.Type < 0)
		{
			OutError.Category = EDvsError::CommandOrder;
			OutError.Message = TEXT("Command outside the tick horizon.");
			return false;
		}
		if (!ValidIdentifier(Command.SenderId) || Command.Payload.Num() > MaxFieldBytes)
		{
			OutError.Category = EDvsError::InvalidField;
			OutError.Message = TEXT("Invalid command field.");
			return false;
		}
		const int64 Size = Command.ByteLength();
		if (Commands.Num() >= MaxCommands || InputBytes + Size + EvidenceOverhead > MaxTranscriptBytes)
		{
			OutError.Category = EDvsError::BudgetExceeded;
			OutError.Message = TEXT("Command budget exceeded.");
			return false;
		}
		// Sorted-set insert with duplicate position rejection.
		int32 InsertAt = Commands.Num();
		for (int32 i = 0; i < Commands.Num(); i++)
		{
			const FMultiplayerDvsCommand& Existing = Commands[i];
			if (Existing.Tick == Command.Tick && Existing.Sequence == Command.Sequence)
			{
				OutError.Category = EDvsError::DuplicateCommand;
				OutError.Message = TEXT("Duplicate tick and sequence.");
				return false;
			}
			if (Existing.Tick > Command.Tick || (Existing.Tick == Command.Tick && Existing.Sequence > Command.Sequence))
			{
				InsertAt = i;
				break;
			}
		}
		Commands.Insert(Command, InsertAt);
		InputBytes += Size;
		return true;
	}

	bool FDvsRecorder::Finish(IMultiplayerDvsSimulation& Simulation, TArray<uint8>& OutTranscript, FDvsError& OutError)
	{
		if (Simulation.GetSimulationId() != SimulationId || Simulation.GetSimulationVersion() != SimulationVersion)
		{
			OutError.Category = EDvsError::IncompatibleSimulation;
			OutError.Message = TEXT("Incompatible DVS simulation.");
			return false;
		}
		if (!ValidIdentifier(GameId) || !ValidIdentifier(MatchId) || !ValidIdentifier(SimulationId) || InitialState.Num() > MaxFieldBytes)
		{
			OutError.Category = EDvsError::InvalidIdentifier;
			OutError.Message = TEXT("Invalid DVS identifier.");
			return false;
		}

		FDvsReplayResult Evidence;
		if (!Run(Simulation, InitialState, Seed, Ticks, Interval, Commands, Evidence, OutError))
		{
			return false;
		}
		FMultiplayerDvsCanonicalWriter Writer;
		Writer.WriteRaw(Header);
		Writer.WriteInt32(Commands.Num());
		for (const FMultiplayerDvsCommand& Command : Commands) Command.Write(Writer);
		if (Writer.Length() + EvidenceOverhead + Evidence.CanonicalResult.Num() > MaxTranscriptBytes)
		{
			OutError.Category = EDvsError::BudgetExceeded;
			OutError.Message = TEXT("Transcript budget exceeded.");
			return false;
		}
		Writer.WriteInt32(Evidence.Checkpoints.Num());
		for (const FDvsCheckpoint& Checkpoint : Evidence.Checkpoints)
		{
			Writer.WriteInt32(Checkpoint.CompletedTicks);
			Writer.WriteBytes(Checkpoint.Digest);
		}
		Writer.WriteBytes(Evidence.CanonicalResult);
		if (Writer.Length() > MaxTranscriptBytes)
		{
			OutError.Category = EDvsError::BudgetExceeded;
			OutError.Message = TEXT("Transcript budget exceeded.");
			return false;
		}
		OutTranscript = Writer.GetBytes();
		return true;
	}
}

// ---------------------------------------------------------------- replay runner

namespace MichitaiDvs
{
	bool Run(IMultiplayerDvsSimulation& Simulation, const TArray<uint8>& InitialState, uint64 Seed,
		int32 Ticks, int32 Interval, const TArray<FMultiplayerDvsCommand>& Commands,
		FDvsReplayResult& OutResult, FDvsError& OutError)
	{
		FMultiplayerDvsCanonicalReader InitialReader(InitialState);
		Simulation.Initialize(InitialReader, Seed);
		InitialReader.RequireEnd();
		if (InitialReader.HasError())
		{
			OutError.Category = InitialReader.GetError();
			OutError.Message = TEXT("Initial state not fully canonical.");
			return false;
		}

		OutResult.Checkpoints.Reset();
		int32 CommandIndex = 0;
		for (int32 Tick = 0; Tick < Ticks; Tick++)
		{
			while (CommandIndex < Commands.Num() && Commands[CommandIndex].Tick == Tick)
			{
				FMultiplayerDvsCanonicalReader PayloadReader(Commands[CommandIndex].Payload);
				Simulation.ApplyCommand(Commands[CommandIndex], PayloadReader);
				PayloadReader.RequireEnd();
				if (PayloadReader.HasError())
				{
					OutError.Category = PayloadReader.GetError();
					OutError.Message = TEXT("Command payload not fully canonical.");
					return false;
				}
				CommandIndex++;
			}
			Simulation.Tick();
			const int32 Completed = Tick + 1;
			if (Completed % Interval == 0 && Completed < Ticks)
			{
				FMultiplayerDvsCanonicalWriter StateWriter;
				Simulation.WriteState(StateWriter);
				FDvsCheckpoint Checkpoint;
				Checkpoint.CompletedTicks = Completed;
				Checkpoint.Digest = HashBytes(StateWriter.GetBytes());
				OutResult.Checkpoints.Add(Checkpoint);
			}
		}

		{
			FMultiplayerDvsCanonicalWriter StateWriter;
			Simulation.WriteState(StateWriter);
			FDvsCheckpoint Final;
			Final.CompletedTicks = Ticks;
			Final.Digest = HashBytes(StateWriter.GetBytes());
			OutResult.Checkpoints.Add(Final);
		}

		FMultiplayerDvsCanonicalWriter ResultWriter;
		Simulation.WriteResult(ResultWriter);
		if (ResultWriter.Length() > MaxFieldBytes)
		{
			OutError.Category = EDvsError::BudgetExceeded;
			OutError.Message = TEXT("Result budget exceeded.");
			return false;
		}
		OutResult.CanonicalResult = ResultWriter.GetBytes();
		return true;
	}

	bool Compare(const TArray<uint8>& Transcript, IMultiplayerDvsSimulation& Simulation,
		FDvsReplayResult& OutResult, int32& OutFirstMismatchTicks, bool& OutResultMatches, FDvsError& OutError)
	{
		OutFirstMismatchTicks = -1;
		OutResultMatches = false;

		if (Transcript.Num() == 0 || Transcript.Num() > MaxTranscriptBytes)
		{
			OutError.Category = EDvsError::InvalidTranscriptSize;
			OutError.Message = TEXT("Invalid transcript size.");
			return false;
		}

		FMultiplayerDvsCanonicalReader Reader(Transcript);
		const int32 Version = Reader.ReadInt32();
		if (!Reader.HasError() && Version != ProtocolVersion)
		{
			OutError.Category = EDvsError::UnsupportedProtocol;
			OutError.Message = TEXT("Unsupported DVS protocol.");
			return false;
		}
		const FString GameId = Reader.ReadString(MaxIdBytes);
		const FString MatchId = Reader.ReadString(MaxIdBytes);
		const FString SimulationId = Reader.ReadString(MaxIdBytes);
		const int32 SimulationVersion = Reader.ReadInt32();
		TArray<uint8> InitialState;
		uint64 Seed = 0;
		int32 Ticks = 0;
		int32 Interval = 0;
		int32 CheckpointCount = 0;

		auto ReaderFailure = [&]() -> bool
		{
			if (!Reader.HasError()) return false;
			OutError.Category = Reader.GetError();
			OutError.Message = TEXT("Malformed canonical transcript.");
			return true;
		};
		if (ReaderFailure()) return false;

		if (!ValidIdentifier(GameId) || !ValidIdentifier(MatchId) || !ValidIdentifier(SimulationId))
		{
			OutError.Category = EDvsError::InvalidIdentifier;
			OutError.Message = TEXT("Invalid DVS identifier.");
			return false;
		}
		if (Simulation.GetSimulationId() != SimulationId || Simulation.GetSimulationVersion() != SimulationVersion)
		{
			OutError.Category = EDvsError::IncompatibleSimulation;
			OutError.Message = TEXT("Incompatible DVS simulation.");
			return false;
		}

		InitialState = Reader.ReadBytes(MaxFieldBytes);
		Seed = Reader.ReadUInt64();
		Ticks = Reader.ReadInt32();
		Interval = Reader.ReadInt32();
		if (ReaderFailure()) return false;
		if (!CheckSchedule(SimulationVersion, Ticks, Interval, CheckpointCount, OutError)) return false;

		const int32 Count = Reader.ReadInt32();
		if (ReaderFailure()) return false;
		if (Count < 0 || Count > MaxCommands)
		{
			OutError.Category = EDvsError::InvalidCommandCount;
			OutError.Message = TEXT("Invalid command count.");
			return false;
		}
		TArray<FMultiplayerDvsCommand> Commands;
		Commands.Reserve(Count);
		for (int32 i = 0; i < Count; i++)
		{
			FMultiplayerDvsCommand Command;
			Command.Tick = Reader.ReadInt32();
			Command.Sequence = Reader.ReadInt32();
			Command.SenderId = Reader.ReadString(MaxIdBytes);
			Command.Type = Reader.ReadInt32();
			Command.Payload = Reader.ReadBytes(MaxFieldBytes);
			if (ReaderFailure()) return false;
			if (Command.Tick < 0 || Command.Sequence < 0 || Command.Type < 0 || Command.Tick >= Ticks ||
				(Commands.Num() > 0 &&
					(Commands.Last().Tick > Command.Tick ||
						(Commands.Last().Tick == Command.Tick && Commands.Last().Sequence >= Command.Sequence))))
			{
				OutError.Category = EDvsError::CommandOrder;
				OutError.Message = TEXT("Command outside canonical tick order.");
				return false;
			}
			Commands.Add(Command);
		}

		if (Reader.ReadInt32() != CheckpointCount)
		{
			if (ReaderFailure()) return false;
			OutError.Category = EDvsError::InvalidCheckpointCount;
			OutError.Message = TEXT("Invalid checkpoint count.");
			return false;
		}
		TArray<TArray<uint8>> Hashes;
		for (int32 i = 0; i < CheckpointCount; i++)
		{
			const int32 ExpectedCompleted = i == CheckpointCount - 1 ? Ticks : (i + 1) * Interval;
			if (Reader.ReadInt32() != ExpectedCompleted)
			{
				if (ReaderFailure()) return false;
				OutError.Category = EDvsError::InvalidCheckpointTick;
				OutError.Message = TEXT("Invalid checkpoint tick.");
				return false;
			}
			TArray<uint8> Hash = Reader.ReadBytes(HashBytes32);
			if (ReaderFailure()) return false;
			if (Hash.Num() != HashBytes32)
			{
				OutError.Category = EDvsError::InvalidHashLength;
				OutError.Message = TEXT("Invalid SHA-256 length.");
				return false;
			}
			Hashes.Add(Hash);
		}
		const TArray<uint8> Claim = Reader.ReadBytes(MaxFieldBytes);
		if (ReaderFailure()) return false;
		Reader.RequireEnd();
		if (ReaderFailure()) return false;

		if (!Run(Simulation, InitialState, Seed, Ticks, Interval, Commands, OutResult, OutError))
		{
			return false;
		}

		for (int32 i = 0; i < CheckpointCount; i++)
		{
			if (OutResult.Checkpoints[i].Digest != Hashes[i])
			{
				OutFirstMismatchTicks = OutResult.Checkpoints[i].CompletedTicks;
				break;
			}
		}
		OutResultMatches = OutResult.CanonicalResult == Claim;
		return true;
	}

	bool Verify(const TArray<uint8>& Transcript, IMultiplayerDvsSimulation& Simulation,
		FDvsReplayResult& OutResult, FDvsError& OutError)
	{
		int32 FirstMismatch = -1;
		bool ResultMatches = false;
		if (!Compare(Transcript, Simulation, OutResult, FirstMismatch, ResultMatches, OutError))
		{
			return false;
		}
		if (FirstMismatch >= 0)
		{
			OutError.Category = EDvsError::StateMismatch;
			OutError.MismatchCompletedTicks = FirstMismatch;
			OutError.Message = FString::Printf(TEXT("State mismatch after %d ticks."), FirstMismatch);
			return false;
		}
		if (!ResultMatches)
		{
			OutError.Category = EDvsError::ResultMismatch;
			OutError.Message = TEXT("Result mismatch.");
			return false;
		}
		return true;
	}
}

// ---------------------------------------------------------------- score sample simulation

FMultiplayerDvsScoreSimulation::FMultiplayerDvsScoreSimulation()
	: Random(0)
{
}

void FMultiplayerDvsScoreSimulation::Initialize(FMultiplayerDvsCanonicalReader& InitialState, uint64 Seed)
{
	Score = InitialState.ReadInt32();
	Random = FMultiplayerDvsRandom(Seed);
	bFailed = false;
}

bool FMultiplayerDvsScoreSimulation::CheckedAdd(int32 Operand)
{
	const int64 Wide = static_cast<int64>(Score) + static_cast<int64>(Operand);
	if (Wide > INT32_MAX || Wide < INT32_MIN) { bFailed = true; return false; }
	Score = static_cast<int32>(Wide);
	return true;
}

bool FMultiplayerDvsScoreSimulation::CheckedMultiply(int32 Operand)
{
	const int64 Wide = static_cast<int64>(Score) * static_cast<int64>(Operand);
	if (Wide > INT32_MAX || Wide < INT32_MIN) { bFailed = true; return false; }
	Score = static_cast<int32>(Wide);
	return true;
}

void FMultiplayerDvsScoreSimulation::ApplyCommand(const FMultiplayerDvsCommand& Command, FMultiplayerDvsCanonicalReader& Payload)
{
	const int32 Operand = Payload.ReadInt32();
	switch (Command.Type)
	{
	case 1: CheckedAdd(Operand); break;
	case 2: CheckedMultiply(Operand); break;
	default: bFailed = true; break;
	}
}

void FMultiplayerDvsScoreSimulation::Tick()
{
	CheckedAdd(static_cast<int32>(Random.NextUInt64() & 3));
}

void FMultiplayerDvsScoreSimulation::WriteState(FMultiplayerDvsCanonicalWriter& Writer)
{
	Writer.WriteInt32(Score);
	Writer.WriteUInt64(Random.State);
}

void FMultiplayerDvsScoreSimulation::WriteResult(FMultiplayerDvsCanonicalWriter& Writer)
{
	Writer.WriteInt32(Score);
}
