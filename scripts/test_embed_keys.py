#!/usr/bin/env python3
"""Tests for embed_keys.py — stdlib unittest plus the `openssl` CLI.

Run:  python3 scripts/test_embed_keys.py
"""

import os
import re
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import embed_keys as ek
import release_keys as rk


def quiet(*_a, **_k):
    pass


@unittest.skipIf(shutil.which("openssl") is None, "openssl not installed")
class EmbedKeysTest(unittest.TestCase):
    def setUp(self):
        self.proj = tempfile.mkdtemp(prefix="ek-test-")
        self.addCleanup(shutil.rmtree, self.proj, ignore_errors=True)
        self.trusted = os.path.join(self.proj, "release-keys", "trusted")
        self.keys = os.path.join(self.proj, "private")
        self.header = os.path.join(self.proj, "src", "services", "release", "trusted_keys_generated.h")

    def read_header(self):
        with open(self.header) as f:
            return f.read()

    def gen(self, kid):
        rk.generate(kid, self.trusted, self.keys, encrypt=False, out=quiet)

    def test_embeds_each_key_as_a_der_public_key(self):
        self.gen("primary")
        self.gen("backup")
        ids = ek.embed(self.proj, release_build=False, log=quiet)
        self.assertEqual(ids, ["backup", "primary"])
        text = self.read_header()
        self.assertIn("kTrustedKeyCount = 2", text)
        rows = re.findall(r'\{"([a-z0-9-]+)", \{((?:0x[0-9a-f]{2}(?:, )?)+)\}\}', text)
        self.assertEqual([r[0] for r in rows], ["backup", "primary"])
        for _id, hexes in rows:
            data = bytes(int(x, 16) for x in hexes.split(", "))
            self.assertEqual(len(data), 91)
            self.assertTrue(data.startswith(ek.SPKI_P256_PREFIX))

    def test_embedded_der_is_the_public_key(self):
        self.gen("primary")
        pem = rk.read_bytes(rk.public_path(self.trusted, "primary"))
        der = ek.public_spki(pem)
        text = rk._openssl(["pkey", "-pubin", "-text", "-noout"], stdin=pem).decode()
        hexdump = "".join(re.findall(r"[0-9a-f]{2}", text.split("pub:")[1].split("ASN1")[0]))
        self.assertTrue(der.hex().endswith(hexdump))   # the point is the tail of the SPKI

    def test_dev_build_with_too_few_keys_warns_and_embeds_what_exists(self):
        self.gen("primary")
        messages = []
        ids = ek.embed(self.proj, release_build=False, log=messages.append)
        self.assertEqual(ids, ["primary"])
        self.assertTrue(any("WARNING" in m for m in messages))
        self.assertIn("kTrustedKeyCount = 1", self.read_header())

    def test_no_keys_still_produces_a_compilable_header(self):
        os.makedirs(self.trusted)
        ek.embed(self.proj, release_build=False, log=quiet)
        text = self.read_header()
        self.assertIn("kTrustedKeyCount = 0", text)
        self.assertIn('{"", {0}},', text)

    def test_release_build_requires_two_keys(self):
        self.gen("primary")
        with self.assertRaises(ek.EmbedError):
            ek.embed(self.proj, release_build=True, log=quiet)
        self.gen("backup")
        ek.embed(self.proj, release_build=True, log=quiet)

    def test_release_build_flag_comes_from_the_environment(self):
        self.gen("primary")
        os.environ[ek.RELEASE_ENV] = "1"
        self.addCleanup(os.environ.pop, ek.RELEASE_ENV, None)
        with self.assertRaises(ek.EmbedError):
            ek.embed(self.proj, log=quiet)

    def test_a_private_key_in_the_trusted_dir_is_refused(self):
        self.gen("primary")
        self.gen("backup")
        shutil.copyfile(rk.private_path(self.keys, "backup"), rk.public_path(self.trusted, "oops"))
        with self.assertRaises(ek.EmbedError):
            ek.embed(self.proj, release_build=False, log=quiet)

    def test_a_non_p256_key_is_refused(self):
        os.makedirs(self.trusted)
        priv = rk._openssl(["genpkey", "-algorithm", "RSA", "-pkeyopt", "rsa_keygen_bits:2048"])
        with open(os.path.join(self.trusted, "rsa.pem"), "wb") as f:
            f.write(rk._openssl(["pkey", "-pubout"], stdin=priv))
        with self.assertRaises(ek.EmbedError):
            ek.embed(self.proj, release_build=False, log=quiet)

    def test_header_is_only_rewritten_when_it_changes(self):
        self.gen("primary")
        self.gen("backup")
        ek.embed(self.proj, release_build=False, log=quiet)
        before = os.stat(self.header).st_mtime_ns
        ek.embed(self.proj, release_build=False, log=quiet)
        self.assertEqual(before, os.stat(self.header).st_mtime_ns)


if __name__ == "__main__":
    unittest.main(verbosity=1)
