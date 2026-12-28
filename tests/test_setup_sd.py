"""Provision disposable test folders only. No real credentials."""
from pathlib import Path
from tempfile import TemporaryDirectory
import hmac
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from setup_sd import provision


class ProvisionTest(unittest.TestCase):
    def setUp(self):
        tmp=TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.card=Path(tmp.name)
        self.values=dict(ssid="Test",password="Test #= pass",network="dhcp",
                         address="0.0.0.0",gateway="0.0.0.0",netmask="0.0.0.0",
                         dns="192.0.2.53",afo="192.0.2.23",debug_host="192.0.2.5",
                         patch_host="192.0.2.6",debug=False,patches=False,ota=False)

    def test_local_only(self):
        provision(self.card,self.values)
        ini=self.card/"M2W"/"CONFIG.INI"
        first=ini.read_bytes()
        self.assertIn(b"password=Test #= pass\r\n",first)
        for setting in [b"debug=0",b"patches=0",b"ota=0",b"pairing_key=\r\n"]:
            self.assertIn(setting,first)
        with self.assertRaises(ValueError):
            provision(self.card,dict(self.values,password="new passphrase"))
        self.assertEqual(first,ini.read_bytes())

    def test_bad_config(self):
        for change in (dict(password="short"),dict(ssid="abc\npatches=1"),
                       dict(ota=True),dict(patches=True),dict(debug=True,debug_host="0.0.0.0")):
            with self.assertRaises(ValueError):
                provision(self.card,dict(self.values,**change))
        self.assertFalse((self.card/"M2W"/"CONFIG.INI").exists())

    def test_profile(self):
        from cryptography.hazmat.primitives.ciphers.aead import AESGCM
        key=bytes(range(32))
        sample=b"remote test.invalid 1194\n<ca>\n<cert>\n<key>\n<tls-auth>\n"
        (self.card/"server.list").write_bytes(b"test.invalid\n")
        (self.card/"test.conf").write_bytes(sample)
        provision(self.card,dict(self.values,patches=True,ota=True),key,self.card)
        blob=(self.card/"M2W"/"VPN0.BIN").read_bytes()
        self.assertNotIn(b"test.invalid",blob)
        aes=AESGCM(hmac.digest(key,b"M2W VPN profiles v1","sha256"))
        self.assertEqual(aes.decrypt(blob[:12],blob[12:],b"0:/M2W/VPN0.BIN"),sample)


if __name__=="__main__":
    unittest.main()
