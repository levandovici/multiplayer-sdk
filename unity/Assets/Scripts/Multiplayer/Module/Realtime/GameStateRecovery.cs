using System;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;
using Michitai.Multiplayer.Core.Rooms;

namespace Michitai.Multiplayer.Module.Realtime
{
    /// <summary>
    /// Reference checkpoint/restore integration for host-authoritative realtime
    /// games. The host periodically persists an opaque authoritative snapshot;
    /// after bounded transport recovery every client fetches the latest durable
    /// checkpoint and invokes the application's restore callback before the
    /// input gate opens. The realtime service never replays traffic lost in
    /// the close/migration window — the checkpoint is the resynchronization
    /// point, not a message log.
    ///
    /// Call Update from a Unity MonoBehaviour each frame. Capture/restore are
    /// application callbacks because simulation ownership and Unity object
    /// lifetimes are game-specific; marshal them to the main thread when they
    /// touch scene objects.
    /// </summary>
    public sealed class GameStateRecovery<TState> : IDisposable where TState : class, new()
    {
        private readonly Client _client;
        private readonly string _playerToken;
        private readonly Realtime _realtime;
        private readonly Func<CancellationToken, Task<TState>> _captureState;
        private readonly Func<TState, GameStateRestoreContext, CancellationToken, Task> _restoreState;
        private readonly Func<bool> _isAuthoritative;
        private readonly bool _automaticCheckpoints;
        private readonly float _checkpointIntervalSeconds;
        private int _checkpointInProgress;
        private int _restoreInProgress;
        private volatile bool _inputGateOpen = true;
        private float _checkpointElapsed;
        private int _lastRecoveryAttempt;
        private bool _disposed;

        /// <summary>Raised after a checkpoint commits. Arguments are state sequence and hash.</summary>
        public event Action<long, string> OnCheckpointSaved;

        /// <summary>Raised after the restore callback succeeds. State is null when no checkpoint exists.</summary>
        public event Action<TState, GameStateRestoreContext> OnStateRestored;

        /// <summary>Raised when a checkpoint write fails. The game should treat sequence conflicts as lost authority.</summary>
        public event Action<string> OnCheckpointFailed;

        /// <summary>Raised when restore cannot complete. InputGateOpen remains false; call RestoreLatestAsync to retry.</summary>
        public event Action<string> OnRestoreFailed;

        /// <summary>False from the first reconnect attempt until restore completes; gate simulation input on this.</summary>
        public bool InputGateOpen => _inputGateOpen && !_realtimeIsRecovering();

        /// <summary>True while a restore cycle is active.</summary>
        public bool IsRestoring => _restoreInProgress != 0;

        /// <summary>Sequence of the last checkpoint written or applied by this process; zero means none.</summary>
        public long LastDurableStateSeq { get; private set; }

        /// <summary>Hash of the last checkpoint written or applied by this process.</summary>
        public string LastDurableStateHash { get; private set; }

        /// <summary>Bounded restore fetch attempts after transport recovery (default 3).</summary>
        public int RestoreMaxAttempts { get; set; } = 3;

        /// <summary>First retry delay for transient checkpoint-read failures in milliseconds (default 250).</summary>
        public int RestoreBaseDelayMs { get; set; } = 250;

        public GameStateRecovery(
            Client client,
            string playerToken,
            Realtime realtime,
            Func<CancellationToken, Task<TState>> captureState,
            Func<TState, GameStateRestoreContext, CancellationToken, Task> restoreState,
            Func<bool> isAuthoritative = null,
            float checkpointIntervalSeconds = 5f,
            bool automaticCheckpoints = true)
        {
            _client = client ?? throw new ArgumentNullException(nameof(client));
            _playerToken = string.IsNullOrWhiteSpace(playerToken) ? throw new ArgumentNullException(nameof(playerToken)) : playerToken;
            _realtime = realtime;
            _captureState = captureState ?? throw new ArgumentNullException(nameof(captureState));
            _restoreState = restoreState ?? throw new ArgumentNullException(nameof(restoreState));
            _isAuthoritative = isAuthoritative ?? (() => false);
            _checkpointIntervalSeconds = checkpointIntervalSeconds;
            _automaticCheckpoints = automaticCheckpoints;

            if (_realtime != null)
            {
                _realtime.OnReconnecting += HandleReconnecting;
                _realtime.OnRecovered += HandleRecovered;
                _realtime.OnRecoveryFailed += HandleRecoveryFailed;
            }
        }

        /// <summary>
        /// Frame tick for automatic host checkpoints. Call from MonoBehaviour.Update.
        /// </summary>
        public void Update(float unscaledDeltaTime)
        {
            if (_disposed || !_automaticCheckpoints || _checkpointIntervalSeconds <= 0f || !InputGateOpen || IsRestoring)
            {
                return;
            }
            if (_checkpointInProgress != 0 || !_isAuthoritative())
            {
                return;
            }
            if (_realtime != null && (!_realtime.IsConnected || _realtime.IsRecovering))
            {
                return;
            }

            _checkpointElapsed += Math.Max(0f, unscaledDeltaTime);
            if (_checkpointElapsed < _checkpointIntervalSeconds)
            {
                return;
            }
            _checkpointElapsed = 0f;
            FireAndForget(CheckpointNowAsync());
        }

        /// <summary>
        /// Captures and writes one authoritative checkpoint. expectedSeq is the
        /// last durable sequence known to this process, preventing a restarted
        /// or stale authority from overwriting a newer checkpoint unnoticed.
        /// </summary>
        public async Task<RoomStateCheckpointWriteResponse> CheckpointNowAsync(string operationId = null, CancellationToken ct = default)
        {
            if (Interlocked.CompareExchange(ref _checkpointInProgress, 1, 0) != 0)
            {
                return null;
            }
            try
            {
                if (!_isAuthoritative())
                {
                    throw new InvalidOperationException("Only the authoritative host can checkpoint game state");
                }
                var state = await _captureState(ct);
                if (state == null)
                {
                    throw new InvalidOperationException("Game-state capture returned null");
                }

                var response = await Rooms.SaveRoomStateCheckpointAsync(
                    _client,
                    _playerToken,
                    state,
                    expectedSeq: LastDurableStateSeq,
                    operationId: operationId,
                    ct: ct);
                if (response != null && response.success)
                {
                    LastDurableStateSeq = response.state_seq;
                    LastDurableStateHash = response.state_hash;
                    EmitCheckpointSaved(response.state_seq, response.state_hash);
                }
                else
                {
                    var message = response == null
                        ? "Game-state checkpoint request did not complete"
                        : response.error ?? response.code ?? "Game-state checkpoint write failed";
                    EmitCheckpointFailed(message);
                    if (response != null && response.code == "state_checkpoint_conflict")
                    {
                        _inputGateOpen = false;
                        FireAndForget(RestoreLatestAsync(automaticRecovery: true, ct: ct));
                    }
                }
                return response;
            }
            catch (OperationCanceledException) when (ct.IsCancellationRequested)
            {
                throw;
            }
            catch (Exception ex)
            {
                EmitCheckpointFailed(ex.Message);
                throw;
            }
            finally
            {
                Interlocked.Exchange(ref _checkpointInProgress, 0);
            }
        }

        /// <summary>
        /// Fetches and applies the latest durable checkpoint. This is automatic
        /// after Realtime recovery and is also public for host-migration or
        /// explicit resynchronization flows. On failure the input gate remains
        /// closed so gameplay input cannot run ahead of authoritative state.
        /// </summary>
        public async Task<GameStateRestoreContext> RestoreLatestAsync(bool automaticRecovery = false, CancellationToken ct = default)
        {
            if (Interlocked.CompareExchange(ref _restoreInProgress, 1, 0) != 0)
            {
                return null;
            }
            _inputGateOpen = false;
            try
            {
                RoomStateCheckpointResponse response = null;
                Exception lastException = null;
                var attempts = Math.Max(1, RestoreMaxAttempts);
                for (var attempt = 1; attempt <= attempts; attempt++)
                {
                    try
                    {
                        response = await Rooms.GetRoomStateCheckpointAsync(_client, _playerToken, ct);
                        if (response != null && response.success)
                        {
                            break;
                        }
                    }
                    catch (OperationCanceledException) when (ct.IsCancellationRequested)
                    {
                        throw;
                    }
                    catch (Exception ex)
                    {
                        lastException = ex;
                    }

                    var retryable = response == null || response.HttpStatusCode == 0 || response.HttpStatusCode == 429 || response.HttpStatusCode >= 500;
                    if (!retryable || attempt == attempts)
                    {
                        break;
                    }
                    await Task.Delay(Math.Min(2000, RestoreBaseDelayMs * (1 << (attempt - 1))), ct);
                }

                if (response == null || !response.success)
                {
                    var message = response != null
                        ? response.error ?? response.code ?? "Game-state checkpoint read failed"
                        : lastException?.Message ?? "Game-state checkpoint read did not complete";
                    EmitRestoreFailed(message);
                    return null;
                }

                var migration = _realtime?.LastRecoveryMigration;
                var context = new GameStateRestoreContext
                {
                    HasCheckpoint = response.has_checkpoint,
                    StateSeq = response.state_seq,
                    StateHash = response.state_hash,
                    AuthorPlayerId = response.author_player_id,
                    AutomaticRecovery = automaticRecovery,
                    RecoveryAttempt = automaticRecovery ? _lastRecoveryAttempt : 0,
                    OwnershipMigrated = migration?.Migrated ?? false,
                    PlacementEpochBefore = migration?.EpochBefore,
                    PlacementEpochAfter = migration?.EpochAfter,
                };

                TState state = null;
                if (response.has_checkpoint)
                {
                    state = response.State<TState>();
                    if (state == null)
                    {
                        EmitRestoreFailed("Game-state checkpoint could not be deserialized");
                        return null;
                    }
                    await _restoreState(state, context, ct);
                    LastDurableStateSeq = response.state_seq;
                    LastDurableStateHash = response.state_hash;
                }
                else
                {
                    LastDurableStateSeq = 0;
                    LastDurableStateHash = null;
                }

                _inputGateOpen = true;
                EmitStateRestored(state, context);
                return context;
            }
            catch (OperationCanceledException) when (ct.IsCancellationRequested)
            {
                throw;
            }
            catch (Exception ex)
            {
                EmitRestoreFailed(ex.Message);
                return null;
            }
            finally
            {
                Interlocked.Exchange(ref _restoreInProgress, 0);
            }
        }

        public void Dispose()
        {
            _disposed = true;
            if (_realtime != null)
            {
                _realtime.OnReconnecting -= HandleReconnecting;
                _realtime.OnRecovered -= HandleRecovered;
                _realtime.OnRecoveryFailed -= HandleRecoveryFailed;
            }
        }

        private bool _realtimeIsRecovering()
        {
            return _realtime != null && _realtime.IsRecovering;
        }

        private void HandleReconnecting(int attempt, int delayMs, RealtimeRecoveryException error)
        {
            _inputGateOpen = false;
        }

        private void HandleRecovered(TokenResponse credentials, int attempt)
        {
            _lastRecoveryAttempt = attempt;
            FireAndForget(RestoreLatestAsync(automaticRecovery: true));
        }

        private void HandleRecoveryFailed(RealtimeRecoveryException error, int attempts)
        {
            _inputGateOpen = false;
        }

        private void FireAndForget(Task task)
        {
            _ = task.ContinueWith(completed =>
            {
                if (completed.Exception != null)
                {
                    Debug.LogWarning($"Game-state recovery task failed: {completed.Exception.GetBaseException().Message}");
                }
            }, TaskContinuationOptions.OnlyOnFaulted);
        }

        private void EmitCheckpointSaved(long seq, string hash)
        {
            try { OnCheckpointSaved?.Invoke(seq, hash); } catch (Exception ex) { Debug.LogWarning($"OnCheckpointSaved callback failed: {ex.Message}"); }
        }

        private void EmitStateRestored(TState state, GameStateRestoreContext context)
        {
            try { OnStateRestored?.Invoke(state, context); } catch (Exception ex) { Debug.LogWarning($"OnStateRestored callback failed: {ex.Message}"); }
        }

        private void EmitCheckpointFailed(string message)
        {
            try { OnCheckpointFailed?.Invoke(message); } catch (Exception ex) { Debug.LogWarning($"OnCheckpointFailed callback failed: {ex.Message}"); }
        }

        private void EmitRestoreFailed(string message)
        {
            try { OnRestoreFailed?.Invoke(message); } catch (Exception ex) { Debug.LogWarning($"OnRestoreFailed callback failed: {ex.Message}"); }
        }
    }
}
