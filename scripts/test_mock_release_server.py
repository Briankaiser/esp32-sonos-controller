#!/usr/bin/env python3
"""Tests for the bench mock release server: real TLS against its own test CA."""

import http.client
import os
import shutil
import ssl
import sys
import tempfile
import threading
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mock_release_server as mrs   # noqa: E402
import release_keys as rk           # noqa: E402
import release_manifest as rm       # noqa: E402


class MockServerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()
        cls.ca = mrs.setup(os.path.join(cls.tmp, "tls"), "opensonos-bench.local",
                           header_path=os.path.join(cls.tmp, "ca.h"))
        trusted, keys = os.path.join(cls.tmp, "trusted"), os.path.join(cls.tmp, "keys")
        rk.generate("bench", trusted, keys, encrypt=False, out=lambda *a: None)
        cls.trusted = trusted
        cls.image = b"firmware-bytes" * 100
        rel = mrs.Release(rk.private_path(keys, "bench"), "bench", cls.image, "2.0.0",
                          "https://localhost/releases")
        cls.srv = mrs.make_server(rel, os.path.join(cls.tmp, "tls"), 0, host="127.0.0.1")
        cls.port = cls.srv.server_address[1]
        threading.Thread(target=cls.srv.serve_forever, daemon=True).start()

    @classmethod
    def tearDownClass(cls):
        cls.srv.shutdown()
        shutil.rmtree(cls.tmp, True)

    def get(self, path, method="GET"):
        ctx = ssl.create_default_context(cafile=self.ca)     # trusts ONLY the test CA
        conn = http.client.HTTPSConnection("localhost", self.port, context=ctx, timeout=5)
        conn.request(method, path)
        r = conn.getresponse()
        body = r.read()
        conn.close()
        return r.status, dict(r.getheaders()), body

    def scenario(self, name):
        self.assertEqual(self.get("/scenario/" + name, "POST")[0], 200)

    def tearDown(self):
        self.scenario("good")

    def test_certificate_chain_validates_and_header_is_written(self):
        self.assertEqual(self.get("/log")[0], 200)
        self.assertIn("kBenchCaPem", open(os.path.join(self.tmp, "ca.h")).read())

    def test_good_manifest_verifies_and_matches_image(self):
        _, _, doc = self.get("/releases/channel-production/manifest-b1.signed")
        m = rm.verify_document(doc, self.trusted)
        self.assertEqual((m["version"], m["board"]), ("2.0.0", "b1"))
        _, _, img = self.get("/releases/image/b1.bin")
        rm.verify_image(m, img)

    def test_bad_signature(self):
        self.scenario("bad-signature")
        _, _, doc = self.get("/releases/channel-production/manifest-b1.signed")
        with self.assertRaises(rm.SignatureError):
            rm.verify_document(doc, self.trusted)

    def test_tampered_image(self):
        self.scenario("tampered-image")
        _, _, doc = self.get("/releases/channel-production/manifest-b1.signed")
        m = rm.verify_document(doc, self.trusted)
        with self.assertRaises(rm.ManifestError):
            rm.verify_image(m, self.get("/releases/image/b1.bin")[2])

    def test_wrong_board_downgrade_and_rc(self):
        self.scenario("wrong-board")
        m = rm.verify_document(self.get("/releases/channel-production/manifest-b1.signed")[2], self.trusted)
        self.assertNotEqual(m["board"], "b1")
        self.scenario("downgrade")
        m = rm.verify_document(self.get("/releases/channel-production/manifest-b1.signed")[2], self.trusted)
        self.assertEqual(m["version"], "0.0.1")
        self.scenario("rc-on-production")
        m = rm.verify_document(self.get("/releases/channel-production/manifest-b1.signed")[2], self.trusted)
        self.assertIn("-rc.", m["version"])

    def test_oversize_not_found_and_bad_redirect(self):
        self.scenario("oversize")
        self.assertGreater(len(self.get("/releases/image/b1.bin")[2]), len(self.image))
        self.scenario("not-found")
        self.assertEqual(self.get("/releases/channel-production/manifest-b1.signed")[0], 404)
        self.scenario("bad-redirect")
        status, headers, _ = self.get("/releases/channel-production/manifest-b1.signed")
        self.assertEqual(status, 302)
        self.assertTrue(headers["Location"].startswith("http://evil"))

    def test_unknown_scenario_rejected_and_log_records_requests(self):
        self.assertEqual(self.get("/scenario/nope", "POST")[0], 400)
        self.get("/reset", "POST")
        self.get("/releases/image/b1.bin")
        import json
        log = json.loads(self.get("/log")[2])
        self.assertTrue(any(e["path"] == "/releases/image/b1.bin" for e in log))


if __name__ == "__main__":
    unittest.main()
