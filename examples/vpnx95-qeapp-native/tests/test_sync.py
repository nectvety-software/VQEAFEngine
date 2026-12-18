import importlib.util
from pathlib import Path
import unittest


PROJECT = Path(__file__).resolve().parents[1]
TOOL = PROJECT / "tools" / "vpngate_sync.py"

CSV = """*vpn_servers
#HostName,IP,Score,Ping,Speed,CountryLong,CountryShort,NumVpnSessions,Uptime,TotalUsers,TotalTraffic,LogType,Operator,Message,OpenVPN_ConfigData_Base64
public-vpn-1,203.0.113.10,1000,8,100000000,Japan,JP,5,1,2,3,2weeks,Owner A,,QUJD
public-vpn-2,198.51.100.7,2000,12,50000000,Viet Nam,VN,9,1,2,3,2weeks,Owner B,,QUJD
*"""


class SyncToolTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location("vpngate_sync", TOOL)
        cls.sync = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.sync)

    def test_parse_csv_skips_headers_and_drops_config(self):
        servers = self.sync.parse_csv(CSV)
        self.assertEqual(len(servers), 2)
        self.assertEqual(servers[0]["hostname"], "public-vpn-1")
        self.assertEqual(servers[0]["ping"], 8)
        self.assertEqual(servers[0]["speed_mbps"], 100)
        self.assertEqual(servers[0]["openvpn_config"], "")
        self.assertEqual(servers[1]["country"], "Viet Nam")

    def test_select_best_first(self):
        servers = self.sync.parse_csv(CSV)
        best = self.sync.select(servers, 1)
        self.assertEqual(best[0]["hostname"], "public-vpn-2")

    def test_render_c_has_accessors(self):
        servers = self.sync.select(self.sync.parse_csv(CSV), 2)
        source = self.sync.render_c(servers)
        self.assertIn("int vpn_server_count(void)", source)
        self.assertIn("return 2;", source)
        self.assertIn('return "public-vpn-2";', source)
        self.assertIn("return 50;", source)  # speed_mbps of public-vpn-2
        self.assertNotIn("vpn_server_t", source)


if __name__ == "__main__":
    unittest.main()
