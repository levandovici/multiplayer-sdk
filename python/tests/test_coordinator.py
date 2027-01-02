import unittest
from unittest.mock import Mock

from multiplayer.core import CoreClient
from multiplayer.module.dvs import Dvs
from multiplayer.module.realtime.mre import MreApi


class CoordinatorTests(unittest.TestCase):
    def test_credentials_and_paths(self):
        session = Mock()
        session.request.return_value = Mock(text='{"success":true,"xp":42}', headers={}, status_code=200)
        client = CoreClient("game", api_private_token="owner", session=session)
        dvs = Dvs(client)
        mre = MreApi(client)
        self.assertEqual(dvs.send({"action": "lookup_manifest"}).data["xp"], 42)
        dvs.send({"action": "progress"}, "player")
        dvs.manage_manifest({})
        client.rooms.get_state_checkpoint_json("player")
        client.rooms.save_state_checkpoint_json("player", {"expected_seq": 0})
        mre.create_room("player", {})
        mre.join_room("player", {})
        mre.issue_connect_ticket("player", {})
        calls = session.request.call_args_list
        self.assertEqual(len(calls), 8)
        for i, path in enumerate(["/api/module/dvs", "/api/module/dvs", "/api/module/dvs/manifest",
                                  "core/game_room.php/state/checkpoint", "core/game_room.php/state/checkpoint",
                                  "module/net.php/create", "module/net.php/join", "module/net.php/ticket"]):
            expected_url = ("https://api.michitai.com" + path) if path.startswith("/") else ("https://api.michitai.com/api/" + path)
            self.assertEqual(calls[i].args, ("GET" if i == 3 else "POST", expected_url))
            headers = calls[i].kwargs["headers"]
            self.assertEqual(headers.get("X-Game-Player-Token"), None if i in (0, 2) else "player")
            self.assertEqual(headers.get("X-Api-Private-Token"), "owner" if i == 2 else None)
        self.assertEqual(calls[4].kwargs["json"], {"expected_seq": 0})
