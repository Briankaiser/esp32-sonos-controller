#!/usr/bin/env python3
"""Tests for scripts/release.py using a temp git repo, a bare local origin and a
fake `gh` that stores uploaded assets on disk and logs every call."""

import io
import json
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release as rel            # noqa: E402
import release_keys as rk        # noqa: E402

FAKE_GH = r'''#!/usr/bin/env python3
import json, os, shutil, sys
state = os.environ["FAKE_GH_STATE"]
args = sys.argv[1:]
with open(os.path.join(state, "log.txt"), "a") as f:
    f.write(" ".join(args) + "\n")
def rel_dir(tag):
    return os.path.join(state, "releases", tag)
def files_in(a):
    return [x for x in a if os.path.isfile(x)]
if args[:2] == ["release", "list"]:
    root = os.path.join(state, "releases")
    tags = sorted(os.listdir(root)) if os.path.isdir(root) else []
    print(json.dumps([{"tagName": t} for t in tags if not t.startswith("channel-")]))
elif args[:2] == ["release", "create"]:
    tag = args[2]
    os.makedirs(rel_dir(tag), exist_ok=True)
    for p in files_in(args[3:]):
        shutil.copy(p, rel_dir(tag))
elif args[:2] == ["release", "view"]:
    sys.exit(0 if os.path.isdir(rel_dir(args[2])) else 1)
elif args[:2] == ["release", "upload"]:
    for p in files_in(args[3:]):
        shutil.copy(p, rel_dir(args[2]))
elif args[:2] == ["release", "download"]:
    d = args[args.index("--dir") + 1]
    for name in os.listdir(rel_dir(args[2])):
        shutil.copy(os.path.join(rel_dir(args[2]), name), d)
    if os.environ.get("FAKE_GH_CORRUPT"):
        for name in os.listdir(d):
            if name.endswith(".bin"):
                with open(os.path.join(d, name), "ab") as f:
                    f.write(b"x")
elif args[:2] == ["release", "edit"]:
    pass
elif args[:2] == ["run", "list"]:
    print("[]")
else:
    sys.exit(2)
'''


def fake_build(repo, env_name, version=None):
    ver = subprocess.run(["git", "describe", "--tags", "--always", "--dirty"], cwd=repo,
                         capture_output=True, text=True).stdout.strip()
    board = os.environ.get("FAKE_BOARD", env_name)
    extra = os.environ.get("FAKE_EXTRA", "")
    ver = os.environ.get("FAKE_VERSION", "v" + version if version else ver)
    data = (b"\x00junk" + b"OPENSONOS_FW_VERSION:" + ver.encode() + b"\x00" +
            b"OPENSONOS_BOARD:" + board.encode() + b"\x00" + extra.encode() + b"tail" * 100)
    path = os.path.join(repo, "fake-%s.bin" % env_name)
    with open(path, "wb") as f:
        f.write(data)
    return path


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.repo = os.path.join(self.tmp, "repo")
        self.origin = os.path.join(self.tmp, "origin.git")
        self.dist = os.path.join(self.tmp, "dist")
        self.state = os.path.join(self.tmp, "ghstate")
        os.makedirs(self.state)
        os.makedirs(os.path.join(self.tmp, "bin"))
        gh = os.path.join(self.tmp, "bin", "gh")
        open(gh, "w").write(FAKE_GH)
        os.chmod(gh, os.stat(gh).st_mode | stat.S_IXUSR)
        subprocess.run(["git", "init", "-q", "--bare", self.origin], check=True)
        subprocess.run(["git", "init", "-q", "-b", "main", self.repo], check=True)
        self.git("config", "user.email", "t@example.com")
        self.git("config", "user.name", "t")
        self.git("remote", "add", "origin", self.origin)
        open(os.path.join(self.repo, "CHANGELOG.md"), "w").write("# Changelog\n\n## [1.0.0]\n- x\n")
        open(os.path.join(self.repo, ".gitignore"), "w").write("fake-*.bin\n")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "init")
        self.trusted = os.path.join(self.tmp, "trusted")
        self.keys = os.path.join(self.tmp, "keys")
        for kid in ("primary", "backup"):
            rk.generate(kid, self.trusted, self.keys, encrypt=False, out=lambda *a: None)
        self.env = {"PATH": os.path.join(self.tmp, "bin") + os.pathsep + os.environ["PATH"],
                    "FAKE_GH_STATE": self.state}
        for k, v in self.env.items():
            self.addCleanup(self._restore, k, os.environ.get(k))
            os.environ[k] = v

    def _restore(self, k, v):
        if v is None:
            os.environ.pop(k, None)
        else:
            os.environ[k] = v

    def git(self, *a):
        return subprocess.run(["git"] + list(a), cwd=self.repo, check=True,
                              capture_output=True, text=True).stdout

    def make(self, version, dry_run=False, envs=("alpha", "beta")):
        return rel.make_release(self.repo, version, list(envs), "primary", self.keys, None,
                                self.trusted, self.dist, dry_run, out=lambda *a: None,
                                warn=lambda m: None, build=fake_build)

    def gh_log(self):
        p = os.path.join(self.state, "log.txt")
        return open(p).read().splitlines() if os.path.exists(p) else []

    def publish(self, version):
        rel.publish_release(self.repo, os.path.join(self.dist, "releases", version), version,
                            self.trusted, out=lambda *a: None, warn=lambda m: None)


class Validation(unittest.TestCase):
    def test_version_forms(self):
        self.assertEqual(rel.validate_version("v1.3.0", "production"), "1.3.0")
        self.assertEqual(rel.validate_version("1.4.0-rc.1", "prerelease"), "1.4.0-rc.1")
        for v, k in (("1.3", "production"), ("1.3.0-rc.1", "production"), ("1.3.0", "prerelease"),
                     ("1.3.0-rc.0", "prerelease"), ("01.3.0", "production")):
            with self.assertRaises(rel.ReleaseError):
                rel.validate_version(v, k)

    def test_increasing(self):
        rel.check_increasing("1.3.1", ["1.3.0", "1.2.0"])
        for v, existing in (("1.3.0", ["1.3.0"]), ("1.2.9", ["1.3.0"]), ("1.3.0-rc.1", ["1.3.0"])):
            with self.assertRaises(rel.ReleaseError):
                rel.check_increasing(v, existing)
        rel.check_increasing("1.4.0", ["1.4.0-rc.2"])      # production may follow its rc
        with self.assertRaises(rel.ReleaseError):
            rel.check_increasing("1.4.0-rc.1", ["1.4.0-rc.1"])
        rel.check_increasing("1.4.0-rc.2", ["1.4.0-rc.1", "1.3.0"])


class Making(Base):
    def test_writes_release_directory(self):
        d = self.make("1.1.0")
        names = sorted(os.listdir(d))
        self.assertEqual(names, ["manifest-alpha.signed", "manifest-beta.signed",
                                 "opensonos-alpha-1.1.0.bin", "opensonos-beta-1.1.0.bin", "release.json"])
        self.assertIn("v1.1.0", self.git("tag", "--list").split())
        self.assertEqual(self.gh_log(), [])                     # no network at all

    def test_directory_reverifies(self):
        d = self.make("1.1.0")
        boards = rel.load_release_dir(d, "1.1.0", self.trusted)
        self.assertEqual(sorted(boards), ["alpha", "beta"])
        with open(boards["alpha"][0], "ab") as f:
            f.write(b"x")
        with self.assertRaises(rel.ReleaseError):
            rel.load_release_dir(d, "1.1.0", self.trusted)

    def test_dry_run_leaves_nothing(self):
        self.assertIsNone(self.make("1.1.0", dry_run=True))
        self.assertNotIn("v1.1.0", self.git("tag", "--list").split())
        self.assertEqual(os.listdir(os.path.join(self.dist, "releases")), [])

    def test_existing_tag_and_directory_refused(self):
        self.make("1.1.0")
        with self.assertRaises(rel.ReleaseError):
            self.make("1.1.0")

    def _refused(self, version="1.1.0", **env):
        for k, v in env.items():
            os.environ[k] = v
            self.addCleanup(os.environ.pop, k, None)
        with self.assertRaises(rel.ReleaseError):
            self.make(version)
        self.assertNotIn("v" + version, self.git("tag", "--list").split())   # tag rolled back
        self.assertEqual(os.listdir(os.path.join(self.dist, "releases")), [])

    def test_build_is_told_its_version_so_shared_tags_do_not_matter(self):
        seen = []
        def spy(repo, env_name, version):
            seen.append(version)
            return fake_build(repo, env_name, version)
        self.git("tag", "v1.0.5")                       # another tag already on this commit
        rel.make_release(self.repo, "1.2.0", ["alpha"], "primary", self.keys, None, self.trusted,
                         self.dist, False, out=lambda *a: None, build=spy)
        self.assertEqual(seen, ["1.2.0"])               # explicit, not inferred from git describe

    def test_version_mismatch_aborts(self):
        self._refused(FAKE_VERSION="3f2a1b9")

    def test_board_mismatch_aborts(self):
        self._refused(FAKE_BOARD="other")

    def test_bench_marker_aborts(self):
        self._refused(FAKE_EXTRA="OPENSONOS_BENCH_UPDATES_ENABLED")

    def test_crash_test_marker_aborts(self):
        self._refused(FAKE_EXTRA="OPENSONOS_BENCH_CRASH_ENABLED")

    def test_display_debug_marker_aborts(self):
        self._refused(FAKE_EXTRA="OPENSONOS_BENCH_DISPLAY_DEBUG")

    def test_build_failure_aborts_everything(self):
        def failing(repo, env_name, version):
            if env_name == "beta":
                raise rel.ReleaseError("build of beta failed")
            return fake_build(repo, env_name, version)
        with self.assertRaises(rel.ReleaseError):
            rel.make_release(self.repo, "1.1.0", ["alpha", "beta"], "primary", self.keys, None,
                             self.trusted, self.dist, False, out=lambda *a: None, build=failing)
        self.assertEqual(os.listdir(os.path.join(self.dist, "releases")), [])
        self.assertNotIn("v1.1.0", self.git("tag", "--list").split())

    def test_tree_checks(self):
        rel.check_tree(self.repo)
        open(os.path.join(self.repo, "dirty.txt"), "w").write("x")
        with self.assertRaises(rel.ReleaseError):
            rel.check_tree(self.repo)
        os.remove(os.path.join(self.repo, "dirty.txt"))
        self.git("checkout", "-q", "-b", "topic")
        open(os.path.join(self.repo, "a.txt"), "w").write("x")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "off main")
        with self.assertRaises(rel.ReleaseError):
            rel.check_tree(self.repo)

    def test_changelog_required(self):
        rel.check_changelog(self.repo, "1.0.0")
        with self.assertRaises(rel.ReleaseError):
            rel.check_changelog(self.repo, "1.1.0")


class Publishing(Base):
    def test_uploads_unchanged_bytes(self):
        d = self.make("1.1.0")
        self.publish("1.1.0")
        up = os.path.join(self.state, "releases", "v1.1.0")
        for name in ("opensonos-alpha-1.1.0.bin", "manifest-beta.signed"):
            self.assertEqual(rel.sha256_file(os.path.join(up, name)), rel.sha256_file(os.path.join(d, name)))
        self.assertIn("refs/tags/v1.1.0", subprocess.run(
            ["git", "ls-remote", self.origin], capture_output=True, text=True).stdout)

    def test_pointer_ordering_and_production_moves_both(self):
        self.make("1.1.0")
        self.publish("1.1.0")
        log = self.gh_log()
        idx = lambda needle: next(i for i, l in enumerate(log) if needle in l)
        self.assertLess(idx("release create v1.1.0"), idx("release download v1.1.0"))
        self.assertLess(idx("release download v1.1.0"), idx("release edit v1.1.0"))
        self.assertLess(idx("release edit v1.1.0"), idx("release upload channel-production"))
        self.assertLess(idx("release edit v1.1.0"), idx("release upload channel-prerelease"))
        for ch in ("production", "prerelease"):
            self.assertTrue(os.path.isfile(os.path.join(self.state, "releases", "channel-" + ch,
                                                        "manifest-alpha.signed")))

    def test_prerelease_moves_only_its_pointer(self):
        self.make("1.2.0-rc.1")
        self.publish("1.2.0-rc.1")
        self.assertTrue(any("upload channel-prerelease" in l for l in self.gh_log()))
        self.assertFalse(any("channel-production" in l for l in self.gh_log()))
        self.assertTrue(any("--prerelease" in l for l in self.gh_log() if "release create v1.2.0-rc.1" in l))

    def test_digest_mismatch_moves_no_pointer(self):
        self.make("1.1.0")
        os.environ["FAKE_GH_CORRUPT"] = "1"
        self.addCleanup(os.environ.pop, "FAKE_GH_CORRUPT", None)
        with self.assertRaises(rel.ReleaseError):
            self.publish("1.1.0")
        self.assertFalse(any("channel-" in l for l in self.gh_log()))
        self.assertFalse(any("release edit" in l for l in self.gh_log()))

    def test_published_later_from_same_files(self):
        d = self.make("1.1.0")
        self.assertEqual(self.gh_log(), [])
        before = rel.sha256_file(os.path.join(d, "manifest-alpha.signed"))
        self.publish("1.1.0")
        self.assertEqual(before, rel.sha256_file(os.path.join(d, "manifest-alpha.signed")))

    def test_published_versions_unreachable_warns(self):
        warnings = []
        os.environ["PATH"] = "/nonexistent"
        self.addCleanup(os.environ.__setitem__, "PATH", self.env["PATH"])
        self.assertEqual(rel.published_versions(warnings.append), [])
        self.assertTrue(warnings)


if __name__ == "__main__":
    unittest.main()
