#!/usr/bin/env python3
"""Tests for release_keys.py — stdlib unittest plus the `openssl` CLI.

Run:  python3 scripts/test_release_keys.py

Every key here is a throwaway generated in a temporary directory. Nothing reads
or writes the real key directory or release-keys/trusted.
"""

import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release_keys as rk

PASS_ENV = "OPENSONOS_TEST_PASSPHRASE"


def quiet(*_args, **_kwargs):
    pass


@unittest.skipIf(shutil.which("openssl") is None, "openssl not installed")
class ReleaseKeysTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="rk-test-")
        self.addCleanup(shutil.rmtree, self.tmp, ignore_errors=True)
        self.trusted = os.path.join(self.tmp, "trusted")
        self.keys = os.path.join(self.tmp, "keys")
        os.environ[PASS_ENV] = "correct horse battery staple"
        self.addCleanup(os.environ.pop, PASS_ENV, None)

    def gen(self, key_id, encrypt=False):
        return rk.generate(key_id, self.trusted, self.keys, encrypt=encrypt,
                           passphrase_env=PASS_ENV if encrypt else None, out=quiet)

    # -- generate ---------------------------------------------------------- #

    def test_generate_writes_private_outside_trusted_and_public_inside(self):
        fp = self.gen("primary")
        priv = rk.private_path(self.keys, "primary")
        pub = rk.public_path(self.trusted, "primary")
        self.assertTrue(os.path.exists(priv))
        self.assertTrue(os.path.exists(pub))
        self.assertEqual(os.stat(priv).st_mode & 0o777, 0o600)
        self.assertIn(b"BEGIN PUBLIC KEY", rk.read_bytes(pub))
        self.assertNotIn(b"PRIVATE", rk.read_bytes(pub))
        self.assertEqual(len(fp), 64)
        self.assertEqual(os.listdir(self.trusted), ["primary.pem"])

    def test_generate_encrypts_by_passphrase(self):
        self.gen("primary", encrypt=True)
        data = rk.read_bytes(rk.private_path(self.keys, "primary"))
        self.assertIn(b"BEGIN ENCRYPTED PRIVATE KEY", data)

    def test_generated_key_is_p256(self):
        self.gen("primary")
        rk.require_p256(rk.read_bytes(rk.public_path(self.trusted, "primary")))

    def test_generate_never_overwrites(self):
        self.gen("primary")
        with self.assertRaises(rk.KeyError_):
            self.gen("primary")
        os.remove(rk.public_path(self.trusted, "primary"))
        with self.assertRaises(rk.KeyError_):  # private key still there
            self.gen("primary")

    def test_generate_refuses_key_dir_inside_repo(self):
        inside = os.path.join(rk.REPO_ROOT, "release-keys", "should-not-exist")
        with self.assertRaises(rk.KeyError_):
            rk.generate("primary", self.trusted, inside, encrypt=False, out=quiet)
        self.assertFalse(os.path.exists(inside))

    def test_invalid_key_ids_rejected(self):
        for bad in ["", "Primary", "a b", "../x", "-lead", "x" * 17, "a.pem"]:
            with self.assertRaises(rk.KeyError_, msg=bad):
                rk.validate_key_id(bad)
        for good in ["primary", "backup-2", "2027a"]:
            rk.validate_key_id(good)

    # -- trust / retire ---------------------------------------------------- #

    def _foreign_public(self, name="foreign"):
        other_trusted = os.path.join(self.tmp, "other-trusted")
        other_keys = os.path.join(self.tmp, "other-keys")
        rk.generate(name, other_trusted, other_keys, encrypt=False, out=quiet)
        return rk.public_path(other_trusted, name), rk.private_path(other_keys, name)

    def test_trust_adds_a_foreign_public_key(self):
        pub, _ = self._foreign_public()
        fp = rk.trust("backup", pub, self.trusted, out=quiet)
        self.assertEqual(rk.trusted_key_ids(self.trusted), ["backup"])
        self.assertEqual(fp, rk.fingerprint(rk.read_bytes(pub)))

    def test_trust_refuses_a_private_key(self):
        _, priv = self._foreign_public()
        with self.assertRaises(rk.KeyError_):
            rk.trust("backup", priv, self.trusted, out=quiet)
        self.assertEqual(rk.trusted_key_ids(self.trusted), [])

    def test_trust_refuses_duplicate_key_under_another_id(self):
        pub, _ = self._foreign_public()
        rk.trust("backup", pub, self.trusted, out=quiet)
        with self.assertRaises(rk.KeyError_):
            rk.trust("backup2", pub, self.trusted, out=quiet)

    def test_trust_refuses_non_p256(self):
        rsa = os.path.join(self.tmp, "rsa.pem")
        priv = rk._openssl(["genpkey", "-algorithm", "RSA", "-pkeyopt", "rsa_keygen_bits:2048"])
        with open(rsa, "wb") as f:
            f.write(rk._openssl(["pkey", "-pubout"], stdin=priv))
        with self.assertRaises(rk.KeyError_):
            rk.trust("rsa", rsa, self.trusted, out=quiet)

    def test_retire_keeps_at_least_two_unless_forced(self):
        self.gen("primary")
        self.gen("backup")
        with self.assertRaises(rk.KeyError_):
            rk.retire("primary", self.trusted, out=quiet)
        self.gen("next")
        rk.retire("primary", self.trusted, out=quiet)
        self.assertEqual(rk.trusted_key_ids(self.trusted), ["backup", "next"])
        # the private key file is left alone
        self.assertTrue(os.path.exists(rk.private_path(self.keys, "primary")))
        rk.retire("backup", self.trusted, force=True, out=quiet)
        self.assertEqual(rk.trusted_key_ids(self.trusted), ["next"])

    def test_retire_unknown_key(self):
        with self.assertRaises(rk.KeyError_):
            rk.retire("nope", self.trusted, out=quiet)

    # -- list / check ------------------------------------------------------ #

    def test_list_reports_which_private_keys_are_local(self):
        self.gen("primary")
        pub, _ = self._foreign_public()
        rk.trust("backup", pub, self.trusted, out=quiet)
        rows = {r[0]: r[2] for r in rk.list_keys(self.trusted, self.keys, out=quiet)}
        self.assertEqual(rows, {"primary": True, "backup": False})

    def test_check_healthy_set(self):
        self.gen("primary", encrypt=True)
        self.gen("backup", encrypt=True)
        self.assertEqual(rk.check(self.trusted, self.keys, passphrase_env=PASS_ENV, out=quiet), [])

    def test_check_flags_too_few_keys(self):
        self.gen("primary")
        problems = rk.check(self.trusted, self.keys, out=quiet)
        self.assertTrue(any("at least 2" in p for p in problems))

    def test_check_flags_mismatched_private_key(self):
        self.gen("primary")
        self.gen("backup")
        shutil.copyfile(rk.private_path(self.keys, "backup"), rk.private_path(self.keys, "primary"))
        problems = rk.check(self.trusted, self.keys, out=quiet)
        self.assertTrue(any("primary" in p and "does NOT match" in p for p in problems))

    def test_check_flags_loose_permissions(self):
        self.gen("primary")
        self.gen("backup")
        os.chmod(rk.private_path(self.keys, "primary"), 0o644)
        problems = rk.check(self.trusted, self.keys, out=quiet)
        self.assertTrue(any("readable by others" in p for p in problems))

    def test_check_flags_wrong_passphrase(self):
        self.gen("primary", encrypt=True)
        self.gen("backup", encrypt=True)
        os.environ[PASS_ENV] = "wrong"
        problems = rk.check(self.trusted, self.keys, passphrase_env=PASS_ENV, out=quiet)
        self.assertEqual(len([p for p in problems if "could not read private key" in p]), 2)

    def test_check_flags_private_key_in_trusted_dir(self):
        self.gen("primary")
        self.gen("backup")
        shutil.copyfile(rk.private_path(self.keys, "backup"), rk.public_path(self.trusted, "oops"))
        problems = rk.check(self.trusted, self.keys, out=quiet)
        self.assertTrue(any(p.startswith("oops:") for p in problems))

    # -- CLI --------------------------------------------------------------- #

    def test_cli_round_trip(self):
        base = ["--trusted-dir", self.trusted, "--key-dir", self.keys]
        self.assertEqual(rk.main(base + ["generate", "primary", "--passphrase-env", PASS_ENV]), 0)
        self.assertEqual(rk.main(base + ["generate", "backup", "--passphrase-env", PASS_ENV]), 0)
        self.assertEqual(rk.main(base + ["list"]), 0)
        self.assertEqual(rk.main(base + ["check", "--passphrase-env", PASS_ENV]), 0)
        self.assertEqual(rk.main(base + ["retire", "backup"]), 2)   # would leave one key
        self.assertEqual(rk.main(base + ["generate", "Bad Id"]), 2)


if __name__ == "__main__":
    unittest.main(verbosity=1)
