#!/usr/bin/env python3
"""Tests for release_manifest.py — stdlib unittest plus the `openssl` CLI.

Run:  python3 scripts/test_release_manifest.py

Uses throwaway keys in a temporary directory.
"""

import hashlib
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release_keys as rk
import release_manifest as rm

PASS_ENV = "OPENSONOS_TEST_PASSPHRASE"
IMAGE = b"\x00firmware image bytes\xff" * 100
URL = "https://github.com/Briankaiser/esp32-sonos-controller/releases/download/v1.3.0/opensonos-b-1.3.0.bin"


def quiet(*_a, **_k):
    pass


@unittest.skipIf(shutil.which("openssl") is None, "openssl not installed")
class ReleaseManifestTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="rm-test-")
        self.addCleanup(shutil.rmtree, self.tmp, ignore_errors=True)
        self.trusted = os.path.join(self.tmp, "trusted")
        self.keys = os.path.join(self.tmp, "keys")
        os.environ[PASS_ENV] = "correct horse battery staple"
        self.addCleanup(os.environ.pop, PASS_ENV, None)
        for kid in ("primary", "backup"):
            rk.generate(kid, self.trusted, self.keys, encrypt=True, passphrase_env=PASS_ENV, out=quiet)

    def priv(self, kid):
        return rk.private_path(self.keys, kid)

    def make(self, kid="primary", version="1.3.0", board="crowpanel_21_round", image=IMAGE):
        payload = rm.build_payload(version, board, URL, image)
        return payload, rm.sign(payload, self.priv(kid), kid, PASS_ENV)

    # -- versions ---------------------------------------------------------- #

    def test_version_parsing_matches_the_device(self):
        for good in ["1.2.3", "v1.2.3", "10.0.7-rc.4", "1.0.0-rc.0"]:
            self.assertIsNotNone(rm.parse_version(good), good)
        for bad in ["", "unknown", "5bafb48", "v1.2.3-5-g1a2b3c4", "1.2.3-dirty", "1.2", "1.2.3.4",
                    "1.2.3-rc", "01.2.3", "1.2.3-rc.01", "vv1.2.3", "99999999999.0.0", "1.2.3 "]:
            self.assertIsNone(rm.parse_version(bad), bad)

    def test_version_ordering(self):
        order = ["0.9.9", "1.2.9", "1.3.0-rc.1", "1.3.0-rc.2", "1.3.0-rc.10", "1.3.0", "1.3.1", "2.0.0-rc.1", "2.0.0"]
        keys = [rm.version_key(rm.parse_version(v)) for v in order]
        self.assertEqual(keys, sorted(keys))
        self.assertEqual(len(set(keys)), len(keys))

    # -- round trip -------------------------------------------------------- #

    def test_sign_and_verify_round_trip(self):
        payload, doc = self.make()
        m = rm.verify_document(doc, self.trusted)
        self.assertEqual(m["version"], "1.3.0")
        self.assertEqual(m["board"], "crowpanel_21_round")
        self.assertEqual(m["size"], len(IMAGE))
        self.assertEqual(m["sha256"], hashlib.sha256(IMAGE).hexdigest())
        rm.verify_image(m, IMAGE)

    def test_v_prefix_is_normalised_in_the_payload(self):
        payload, doc = self.make(version="v1.3.0")
        self.assertEqual(rm.verify_document(doc, self.trusted)["version"], "1.3.0")

    def test_backup_key_signs_equally(self):
        _, doc = self.make(kid="backup")
        self.assertEqual(rm.verify_document(doc, self.trusted)["version"], "1.3.0")

    def test_document_layout(self):
        payload, doc = self.make()
        header, rest = doc.split(b"\n", 1)
        self.assertTrue(header.startswith(b"opensonos-manifest 1 primary "))
        self.assertEqual(rest, payload)
        self.assertLessEqual(len(doc), rm.MAX_MANIFEST_BYTES)

    # -- tampering --------------------------------------------------------- #

    def test_every_payload_byte_is_covered_by_the_signature(self):
        payload, doc = self.make()
        offset = len(doc) - len(payload)
        for i in range(len(payload)):
            tampered = bytearray(doc)
            tampered[offset + i] ^= 0x01
            with self.assertRaises(rm.ManifestError, msg="byte %d" % i):
                rm.verify_document(bytes(tampered), self.trusted)

    def test_signature_is_checked_before_the_payload_is_parsed(self):
        _, doc = self.make()
        header = doc.split(b"\n", 1)[0]
        with self.assertRaises(rm.SignatureError):
            rm.verify_document(header + b"\nnot json at all", self.trusted)

    def test_unknown_key_id(self):
        _, doc = self.make()
        doc = doc.replace(b"manifest 1 primary", b"manifest 1 stranger", 1)
        with self.assertRaises(rm.SignatureError):
            rm.verify_document(doc, self.trusted)

    def test_signature_from_the_wrong_key(self):
        payload = rm.build_payload("1.3.0", "b", URL, IMAGE)
        doc = rm.sign(payload, self.priv("backup"), "primary", PASS_ENV)   # labelled primary
        with self.assertRaises(rm.SignatureError):
            rm.verify_document(doc, self.trusted)

    def test_retired_key_is_no_longer_accepted(self):
        _, doc = self.make(kid="primary")
        rk.generate("next", self.trusted, self.keys, encrypt=False, out=quiet)
        rk.retire("primary", self.trusted, out=quiet)
        with self.assertRaises(rm.SignatureError):
            rm.verify_document(doc, self.trusted)
        _, doc2 = self.make(kid="backup")
        rm.verify_document(doc2, self.trusted)

    def test_wrong_passphrase_fails_to_sign(self):
        os.environ[PASS_ENV] = "wrong"
        with self.assertRaises(rm.ManifestError):
            rm.sign(b"{}", self.priv("primary"), "primary", PASS_ENV)

    # -- image checks ------------------------------------------------------ #

    def test_verify_image_catches_size_and_digest(self):
        _, doc = self.make()
        m = rm.verify_document(doc, self.trusted)
        with self.assertRaises(rm.ManifestError):
            rm.verify_image(m, IMAGE + b"x")
        with self.assertRaises(rm.ManifestError):
            rm.verify_image(m, IMAGE[:-1] + b"X")

    # -- document structure ------------------------------------------------ #

    def test_header_rules(self):
        payload, doc = self.make()
        sig = doc.split(b"\n", 1)[0].split(b" ")[3]
        bad = [
            b"",
            b"no newline at all",
            b"opensonos-manifest 2 primary " + sig + b"\n" + payload,
            b"opensonos-manifest 1 PRIMARY " + sig + b"\n" + payload,
            b"opensonos-manifest 1 primary \n" + payload,
            b"opensonos-manifest 1 primary !!!!\n" + payload,
            b"opensonos-manifest 1 primary " + sig + b"\n",
            b"opensonos-manifest 1 " + sig + b"\n" + payload,
        ]
        for d in bad:
            with self.assertRaises(rm.ManifestError, msg=d[:50]):
                rm.verify_document(d, self.trusted)

    def test_oversize_manifest_is_refused_to_sign_and_to_read(self):
        payload = rm.build_payload("1.3.0", "b", URL, IMAGE)
        padded = payload[:-1] + b',"pad":"' + b"a" * 5000 + b'"}'
        with self.assertRaises(rm.ManifestError):
            rm.sign(padded, self.priv("primary"), "primary", PASS_ENV)
        with self.assertRaises(rm.ManifestError):
            rm.split_document(b"x" * (rm.MAX_MANIFEST_BYTES + 1))

    def test_payload_rules_match_the_device(self):
        good = rm.build_payload("1.3.0", "b", URL, IMAGE).decode()
        sha = hashlib.sha256(IMAGE).hexdigest()
        cases = [
            good.replace('"schema":1', '"schema":2'),
            good.replace('"version":"1.3.0"', '"version":"latest"'),
            good.replace('"version":"1.3.0"', '"version":"1.3.0-5-gabc"'),
            good.replace("https://github.com", "http://github.com"),
            good.replace("https://github.com", "https:///github.com"),
            good.replace('"size":%d' % len(IMAGE), '"size":0'),
            good.replace('"size":%d' % len(IMAGE), '"size":"%d"' % len(IMAGE)),
            good.replace('"size":%d' % len(IMAGE), '"size":1.5'),
            good.replace(sha, sha.upper()),
            good.replace(sha, sha[:-1]),
            good.replace('"schema":1,', '"schema":1,"schema":1,'),
            good.replace('"schema":1,', ""),
            good.replace('"schema":1,', '"schema":1,"x":true,'),
            good.replace('"schema":1,', '"schema":1,"x":null,'),
            good.replace('"board":"b",', '"board":"",'),
            good + "x",
            "[]",
            "",
        ]
        for c in cases:
            with self.assertRaises(rm.ManifestError, msg=c[:80]):
                rm.parse_payload(c.encode())
        rm.parse_payload(good.encode())
        rm.parse_payload(good.replace('"schema":1,', '"schema":1,"note":"hi","n":3,').encode())  # unknown keys ok

    def test_build_payload_validates(self):
        for args in [("latest", "b", URL, IMAGE), ("1.3.0", "", URL, IMAGE),
                     ("1.3.0", "b", "http://x", IMAGE), ("1.3.0", "b", URL, b"")]:
            with self.assertRaises(rm.ManifestError):
                rm.build_payload(*args)


if __name__ == "__main__":
    unittest.main(verbosity=1)
