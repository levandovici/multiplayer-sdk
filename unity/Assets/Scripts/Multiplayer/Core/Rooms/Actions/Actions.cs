using System;
using System.Collections.Generic;
using System.Linq;
using System.Net.Http;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;

namespace Michitai.Multiplayer.Core.Rooms.Actions
{
    /// <summary>
    /// Provides static methods for managing room actions.
    /// Handles submitting actions, polling for completed actions, retrieving pending actions, and completing actions.
    /// Uses Unity's JsonUtility for serialization.
    /// </summary>
    public static class Actions
    {
        /// <summary>
        /// Submits an action to target players in the room.
        /// </summary>
        /// <typeparam name="T">The type of action data.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's authentication token.</param>
        /// <param name="request">The action submission request containing targets and data.</param>
        /// <param name="ct">Cancellation token.</param>
        /// <returns>Task containing the action submission response.</returns>
        public static Task<ActionSubmitResponse> SubmitActionAsync<T>(Client client, string playerToken, SubmitAction<T> request, CancellationToken ct = default) where T : class, new()
            => client.Send<ActionSubmitResponse>(HttpMethod.Post, client.Url(Endpoints.GameRoomActions),
                new ActionSubmitRequest(request.TargetPlayers, request.ActionType, JsonUtility.ToJson(request.RequestData), request.TargetPlayersIds, request.OperationId), ct, playerToken: playerToken);

        /// <summary>
        /// Polls for completed actions that were targeted to the current player.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's authentication token.</param>
        /// <param name="ct">Cancellation token.</param>
        /// <returns>Task containing the poll actions response with completed actions.</returns>
        public static Task<ActionPollResponse> PollActionsAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<ActionPollResponse>(HttpMethod.Get, client.Url(Endpoints.GameRoomActionsPoll), null, ct, playerToken: playerToken);

        /// <summary>
        /// Retrieves pending actions that need to be completed by the host.
        /// Only the host can retrieve pending actions.
        /// </summary>
        /// <typeparam name="T">The type of action data.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's authentication token.</param>
        /// <param name="ct">Cancellation token.</param>
        /// <returns>Task containing the pending actions response.</returns>
        public static Task<ActionPendingResponse<T>> GetPendingActionsAsync<T>(Client client, string playerToken, CancellationToken ct = default) where T : class, new()
            => client.Send<ActionPendingResponse<T>>(HttpMethod.Get, client.Url(Endpoints.GameRoomActionsPending), null, ct, playerToken: playerToken);

        /// <summary>
        /// Marks an action as complete with an optional response.
        /// Only the host can complete actions.
        /// </summary>
        /// <typeparam name="T">The type of response data.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="actionId">The ID of the action to complete.</param>
        /// <param name="playerToken">The player's authentication token.</param>
        /// <param name="request">The action completion request containing status and response data.</param>
        /// <param name="ct">Cancellation token.</param>
        /// <returns>Task containing the action completion response.</returns>
        public static Task<ActionCompleteResponse> CompleteActionAsync<T>(Client client, string actionId, string playerToken, ActionComplete<T> request, CancellationToken ct = default) where T : class, new()
            => client.Send<ActionCompleteResponse>(HttpMethod.Post, client.Url(string.Format(Endpoints.GameRoomActionComplete, actionId)),
                new ActionCompleteRequest(request.Status.ToString().ToLower(), JsonUtility.ToJson(request.ResponseData), request.OperationId), ct, playerToken: playerToken);
    }
}
