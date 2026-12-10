#!/usr/bin/env python3
"""Make and publish an OpenSonos firmware release.

  scripts/release.py prerelease 1.4.0-rc.1      make + publish
  scripts/release.py production 1.4.0           make + publish
  scripts/release.py production 1.4.0 --no-publish    make only (no network)
  scripts/release.py prerelease 1.4.0-rc.1 --dry-run  check everything, keep nothing
  scripts/release.py publish 1.4.0              publish a release made earlier

Making a release tags the commit, builds every board locally, checks each image,
signs a manifest per board with the offline key, self-verifies the signatures
against the trusted public keys and writes dist/releases/<version>/. That
directory IS the release: publishing uploads exactly those files, and
`fleet_update.py --release-dir` deploys exactly those files over the LAN.
Making needs no internet; only publishing talks to GitHub (through `gh`).
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release_keys as rk          # noqa: E402
import release_manifest as rm      # noqa: E402

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_ENVS = ["crowpanel_21_round", "ref_rect_stub"]
GITHUB_REPO = "Briankaiser/esp32-sonos-controller"
DOWNLOAD_BASE = "https://github.com/%s/releases/download" % GITHUB_REPO
CHANNELS = ("production", "prerelease")
FW_MARKER = b"OPENSONOS_FW_VERSION:"
BOARD_MARKER = b"OPENSONOS_BOARD:"
BENCH_MARKER = b"OPENSONOS_BENCH_UPDATES_ENABLED"
BENCH_CRASH_MARKER = b"OPENSONOS_BENCH_CRASH_ENABLED"
BENCH_DISPLAY_MARKER = b"OPENSONOS_BENCH_DISPLAY_DEBUG"
DEFAULT_PASSPHRASE_ENV = "OPENSONOS_KEY_PASSPHRASE"

PRODUCTION_RE = re.compile(r"^(0|[1-9]\d{0,8})\.(0|[1-9]\d{0,8})\.(0|[1-9]\d{0,8})$")
PRERELEASE_RE = re.compile(r"^(0|[1-9]\d{0,8})\.(0|[1-9]\d{0,8})\.(0|[1-9]\d{0,8})-rc\.[1-9]\d{0,8}$")


class ReleaseError(Exception):
    pass


# --------------------------------------------------------------------------- #
# small helpers
# --------------------------------------------------------------------------- #

def image_name(board, version):
    return "opensonos-%s-%s.bin" % (board, version)


def manifest_name(board):
    return "manifest-%s.signed" % board


def image_url(board, version):
    return "%s/v%s/%s" % (DOWNLOAD_BASE, version, image_name(board, version))


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def run(cmd, cwd=None, env=None, check=True, capture=True):
    try:
        proc = subprocess.run(cmd, cwd=cwd, env=env, text=True,
                              stdout=subprocess.PIPE if capture else None,
                              stderr=subprocess.PIPE if capture else None)
    except OSError as e:
        raise ReleaseError("cannot run %s: %s" % (cmd[0], e))
    if check and proc.returncode != 0:
        detail = (proc.stderr or proc.stdout or "").strip().splitlines()
        raise ReleaseError("%s failed: %s" % (" ".join(cmd[:3]), detail[-1] if detail else "exit %d" % proc.returncode))
    return proc


def git(repo, *args, check=True):
    return run(["git"] + list(args), cwd=repo, check=check)


def gh_available():
    return shutil.which("gh") is not None


def gh(*args, check=True):
    return run(["gh"] + list(args) + [], check=check)


def channel_of(version):
    return "prerelease" if PRERELEASE_RE.match(version) else "production"


# --------------------------------------------------------------------------- #
# validation
# --------------------------------------------------------------------------- #

def validate_version(version, kind):
    """kind is 'prerelease' or 'production'. Returns the version (no leading v)."""
    version = version[1:] if version.startswith("v") else version
    if kind == "production" and not PRODUCTION_RE.match(version):
        raise ReleaseError("production versions look like 1.3.0 (got %r)" % version)
    if kind == "prerelease" and not PRERELEASE_RE.match(version):
        raise ReleaseError("prerelease versions look like 1.4.0-rc.1 (got %r)" % version)
    return version


def local_versions(repo):
    out = git(repo, "tag", "--list", "v*").stdout.split()
    return [t[1:] for t in out if rm.parse_version(t) is not None]


def published_versions(warn):
    """Versions with a published GitHub release; [] (with a warning) if unreachable."""
    if not gh_available():
        warn("gh not installed: published versions not checked")
        return []
    proc = gh("release", "list", "--limit", "200", "--json", "tagName", check=False)
    if proc.returncode != 0:
        warn("could not list published releases (offline?): published versions not checked")
        return []
    try:
        tags = [r["tagName"] for r in json.loads(proc.stdout or "[]")]
    except (ValueError, KeyError, TypeError):
        warn("unreadable release list: published versions not checked")
        return []
    return [t[1:] for t in tags if rm.parse_version(t) is not None]


def check_increasing(version, existing):
    """The version must be strictly greater than every existing version on its channel."""
    ch = channel_of(version)
    pool = [v for v in existing if ch == "prerelease" or channel_of(v) == "production"]
    for v in pool:
        if rm.version_key(rm.parse_version(version)) <= rm.version_key(rm.parse_version(v)):
            raise ReleaseError("version %s is not greater than existing %s" % (version, v))


def check_tree(repo):
    if git(repo, "status", "--porcelain").stdout.strip():
        raise ReleaseError("the working tree has uncommitted changes")
    branch = git(repo, "rev-parse", "--verify", "-q", "main", check=False)
    if branch.returncode != 0:
        raise ReleaseError("there is no local 'main' branch")
    if git(repo, "merge-base", "--is-ancestor", "HEAD", "main", check=False).returncode != 0:
        raise ReleaseError("HEAD is not on main")


def check_changelog(repo, version):
    path = os.path.join(repo, "CHANGELOG.md")
    try:
        text = open(path, encoding="utf-8").read()
    except OSError:
        raise ReleaseError("CHANGELOG.md not found")
    if not re.search(r"^## \[v?%s\]" % re.escape(version), text, re.M):
        raise ReleaseError("CHANGELOG.md has no entry for %s" % version)


# --------------------------------------------------------------------------- #
# build and image checks
# --------------------------------------------------------------------------- #

def find_pio():
    """pio on PATH, else PlatformIO's own install (not on PATH by default)."""
    found = shutil.which("pio")
    if found:
        return found
    fallback = os.path.join(os.path.expanduser("~"), ".platformio", "penv", "bin", "pio")
    if os.path.isfile(fallback):
        return fallback
    raise ReleaseError("PlatformIO (`pio`) not found on PATH or in ~/.platformio/penv/bin")


def build_env(repo, env_name, version):
    """Builds one board env as a release build; returns the image path."""
    env = dict(os.environ, OPENSONOS_RELEASE_BUILD="1", OPENSONOS_VERSION="v" + version)
    proc = run([find_pio(), "run", "-e", env_name], cwd=repo, env=env, check=False)
    if proc.returncode != 0:
        tail = (proc.stdout or "").strip().splitlines()[-3:]
        raise ReleaseError("build of %s failed:\n  %s" % (env_name, "\n  ".join(tail)))
    path = os.path.join(repo, ".pio", "build", env_name, "firmware.bin")
    if not os.path.isfile(path):
        raise ReleaseError("build of %s produced no firmware.bin" % env_name)
    return path


def embedded(data, marker):
    i = data.find(marker)
    if i < 0:
        return None
    start = i + len(marker)
    end = data.find(b"\x00", start)
    if end < 0:
        return None
    return data[start:end].decode("ascii", "replace").strip() or None


def check_image(data, version, board):
    """Pre-sign checks on a built image. Raises ReleaseError."""
    v = embedded(data, FW_MARKER)
    if v is None:
        raise ReleaseError("%s: image has no embedded firmware version" % board)
    if v.lstrip("v") != version:
        raise ReleaseError("%s: image reports version %r, expected %r" % (board, v, version))
    b = embedded(data, BOARD_MARKER)
    if b != board:
        raise ReleaseError("%s: image reports board %r" % (board, b))
    if BENCH_MARKER in data:
        raise ReleaseError("%s: image contains the bench update-test option" % board)
    if BENCH_CRASH_MARKER in data:
        raise ReleaseError("%s: image contains the crash-test option" % board)
    if BENCH_DISPLAY_MARKER in data:
        raise ReleaseError("%s: image contains the display-debug option" % board)


# --------------------------------------------------------------------------- #
# making a release
# --------------------------------------------------------------------------- #

PROMPTED_ENV = "OPENSONOS_PROMPTED_PASSPHRASE"


def resolve_passphrase(private_path, passphrase_env):
    """Returns the env var name that holds the key's passphrase, or None for an
    unencrypted key. Prompts once here (before the long builds' result is needed
    by every board) rather than leaving it to openssl, which cannot prompt when
    its stdin/stderr are piped."""
    if passphrase_env:
        return passphrase_env
    with open(private_path, "rb") as f:
        if b"ENCRYPTED" not in f.read(200):
            return None
    import getpass
    try:
        os.environ[PROMPTED_ENV] = getpass.getpass("Passphrase for %s: " % os.path.basename(private_path))
    except (EOFError, KeyboardInterrupt):
        raise ReleaseError("no terminal to read the passphrase from; run this in a real "
                           "terminal tab, or use --passphrase-env VAR")
    return PROMPTED_ENV


def make_release(repo, version, envs, key_id, key_dir, passphrase_env, trusted_dir,
                 dist_root, dry_run, out=print, warn=None, build=None):
    """Tags, builds, checks, signs and writes dist/releases/<version>/.
    Returns the release directory (None for a dry run)."""
    warn = warn or (lambda m: print("warning: " + m, file=sys.stderr))
    build = build or build_env
    tag = "v" + version
    final = os.path.join(dist_root, "releases", version)
    if os.path.exists(final):
        raise ReleaseError("%s already exists" % final)
    if git(repo, "rev-parse", "-q", "--verify", "refs/tags/" + tag, check=False).returncode == 0:
        raise ReleaseError("tag %s already exists" % tag)
    private = rk.private_path(key_dir, key_id)
    if not os.path.isfile(private):
        raise ReleaseError("signing key not found: %s" % private)
    passphrase_env = resolve_passphrase(private, passphrase_env)

    os.makedirs(os.path.join(dist_root, "releases"), exist_ok=True)
    staging = tempfile.mkdtemp(prefix=".making-%s-" % version, dir=os.path.join(dist_root, "releases"))
    git(repo, "tag", tag)
    ok = False
    try:
        digests = {}
        for env_name in envs:
            out("building %s ..." % env_name)
            path = build(repo, env_name, version)
            with open(path, "rb") as f:
                data = f.read()
            check_image(data, version, env_name)
            payload = rm.build_payload(version, env_name, image_url(env_name, version), data)
            try:
                doc = rm.sign(payload, private, key_id, passphrase_env)
                manifest = rm.verify_document(doc, trusted_dir)
                rm.verify_image(manifest, data)
            except rm.ManifestError as e:
                raise ReleaseError("%s: signing failed: %s" % (env_name, e))
            with open(os.path.join(staging, image_name(env_name, version)), "wb") as f:
                f.write(data)
            with open(os.path.join(staging, manifest_name(env_name)), "wb") as f:
                f.write(doc)
            digests[env_name] = manifest["sha256"]
            out("  %s  %s" % (manifest["sha256"][:16], image_name(env_name, version)))
        with open(os.path.join(staging, "release.json"), "w") as f:
            json.dump({"version": version, "channel": channel_of(version), "key_id": key_id,
                       "images": digests}, f, indent=2, sort_keys=True)
        ok = True
    finally:
        if not ok or dry_run:
            git(repo, "tag", "-d", tag, check=False)
            shutil.rmtree(staging, ignore_errors=True)
    if dry_run:
        out("dry run: checks passed; no tag or directory kept")
        return None
    os.rename(staging, final)
    out("release %s written to %s" % (version, final))
    return final


# --------------------------------------------------------------------------- #
# publishing
# --------------------------------------------------------------------------- #

def load_release_dir(release_dir, version, trusted_dir):
    """Re-verifies a release directory; returns {board: (image_path, manifest_path)}."""
    meta_path = os.path.join(release_dir, "release.json")
    try:
        with open(meta_path) as f:
            meta = json.load(f)
    except (OSError, ValueError):
        raise ReleaseError("%s is not a release directory (no release.json)" % release_dir)
    if meta.get("version") != version:
        raise ReleaseError("directory holds %s, not %s" % (meta.get("version"), version))
    boards = {}
    for board in sorted(meta["images"]):
        img = os.path.join(release_dir, image_name(board, version))
        man = os.path.join(release_dir, manifest_name(board))
        try:
            with open(img, "rb") as f:
                data = f.read()
            with open(man, "rb") as f:
                doc = f.read()
            manifest = rm.verify_document(doc, trusted_dir)
            rm.verify_image(manifest, data)
        except (OSError, rm.ManifestError) as e:
            raise ReleaseError("%s: %s" % (board, e))
        if manifest["version"] != version or manifest["board"] != board:
            raise ReleaseError("%s: manifest names %s/%s" % (board, manifest["version"], manifest["board"]))
        boards[board] = (img, man)
    return boards


def ci_digests(tag, warn):
    """Best-effort: the digests CI recorded for this tag, or None."""
    if not gh_available():
        warn("gh not installed: CI digests not compared")
        return None
    proc = gh("run", "list", "--workflow", "release.yml", "--branch", tag, "--limit", "1",
              "--json", "databaseId,conclusion", check=False)
    try:
        runs = json.loads(proc.stdout or "[]")
    except ValueError:
        runs = []
    if proc.returncode != 0 or not runs or runs[0].get("conclusion") != "success":
        warn("no successful CI build for %s yet: digests not compared" % tag)
        return None
    tmp = tempfile.mkdtemp(prefix="opensonos-ci-")
    try:
        got = gh("run", "download", str(runs[0]["databaseId"]), "-n", "digests", "-D", tmp, check=False)
        path = os.path.join(tmp, "SHA256SUMS")
        if got.returncode != 0 or not os.path.isfile(path):
            warn("CI digests unavailable: not compared")
            return None
        out = {}
        for line in open(path).read().splitlines():
            parts = line.split()
            if len(parts) == 2:
                out[parts[1]] = parts[0]
        return out
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def publish_release(repo, release_dir, version, trusted_dir, out=print, warn=None):
    warn = warn or (lambda m: print("warning: " + m, file=sys.stderr))
    tag = "v" + version
    channel = channel_of(version)
    boards = load_release_dir(release_dir, version, trusted_dir)
    if git(repo, "rev-parse", "-q", "--verify", "refs/tags/" + tag, check=False).returncode != 0:
        raise ReleaseError("tag %s does not exist locally" % tag)
    if not gh_available():
        raise ReleaseError("publishing needs the GitHub CLI (`gh`)")

    files = []
    for board in boards:
        files += [boards[board][0], boards[board][1]]

    out("pushing tag %s ..." % tag)
    git(repo, "push", "origin", "refs/tags/" + tag)

    # CI cross-check: informational only.
    ci = ci_digests(tag, warn)
    if ci is not None:
        for board, (img, _man) in boards.items():
            theirs = ci.get(image_name(board, version))
            ours = sha256_file(img)
            if theirs is None:
                warn("CI has no digest for %s" % board)
            elif theirs != ours:
                warn("CI digest for %s differs from the local build" % board)
            else:
                out("  CI digest matches for %s" % board)

    # A draft release until every asset is verified, so devices never see a half release.
    args = ["release", "create", tag, "--draft", "--title", "OpenSonos %s" % version,
            "--notes", "OpenSonos firmware %s" % version, "--verify-tag"]
    if channel == "prerelease":
        args.append("--prerelease")
    gh(*(args + files))

    tmp = tempfile.mkdtemp(prefix="opensonos-verify-")
    try:
        gh("release", "download", tag, "--dir", tmp, "--pattern", "*")
        for path in files:
            name = os.path.basename(path)
            got = os.path.join(tmp, name)
            if not os.path.isfile(got) or sha256_file(got) != sha256_file(path):
                raise ReleaseError("uploaded %s does not match the local file; nothing published" % name)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    out("uploaded assets verified")
    gh("release", "edit", tag, "--draft=false")

    # Pointers last. Production moves both; a prerelease moves only its own.
    pointer_files = [boards[b][1] for b in boards]
    for ch in (CHANNELS if channel == "production" else ("prerelease",)):
        ptr = "channel-" + ch
        if gh("release", "view", ptr, check=False).returncode != 0:
            gh("release", "create", ptr, "--title", "Channel: " + ch,
               "--notes", "Static pointer for devices on the %s channel. Do not edit." % ch,
               *(["--prerelease"] if ch == "prerelease" else []))
        gh(*(["release", "upload", ptr] + pointer_files + ["--clobber"]))
        out("channel %s now at %s" % (ch, version))


# --------------------------------------------------------------------------- #
# command line
# --------------------------------------------------------------------------- #

def parse_args(argv):
    p = argparse.ArgumentParser(description="Make and publish an OpenSonos release.")
    sub = p.add_subparsers(dest="cmd", required=True)

    def common(sp):
        sp.add_argument("--key-id", help="signing key id (default: the only key in the key directory)")
        sp.add_argument("--key-dir", help="private key directory (default: $OPENSONOS_KEY_DIR or ~/.opensonos/keys)")
        sp.add_argument("--trusted-dir", default=rk.DEFAULT_TRUSTED_DIR)
        sp.add_argument("--passphrase-env", default=None,
                        help="environment variable holding the key passphrase "
                             "(default: prompt on the terminal)")
        sp.add_argument("--dist", default=os.path.join(REPO_ROOT, "dist"))
        sp.add_argument("--repo", default=REPO_ROOT, help=argparse.SUPPRESS)

    for kind in ("prerelease", "production"):
        sp = sub.add_parser(kind, help="make and publish a %s release" % kind)
        sp.add_argument("version")
        sp.add_argument("--no-publish", action="store_true", help="stop after making the release (no network)")
        sp.add_argument("--dry-run", action="store_true", help="check everything; keep no tag or directory")
        sp.add_argument("--env", action="append", dest="envs", help="board env (repeatable; default: all)")
        common(sp)
    sp = sub.add_parser("publish", help="publish a release made earlier")
    sp.add_argument("version")
    common(sp)
    return p.parse_args(argv)


def pick_key(args):
    key_dir = rk.resolve_key_dir(args.key_dir)
    if args.key_id:
        return args.key_id, key_dir
    ids = [n[:-len(rk.PRIVATE_SUFFIX)] for n in sorted(os.listdir(key_dir))
           if n.endswith(rk.PRIVATE_SUFFIX)] if os.path.isdir(key_dir) else []
    if len(ids) != 1:
        raise ReleaseError("pass --key-id (found %d keys in %s)" % (len(ids), key_dir))
    return ids[0], key_dir


def main(argv=None):
    args = parse_args(argv if argv is not None else sys.argv[1:])
    try:
        if args.cmd == "publish":
            version = validate_version(args.version, channel_of(args.version.lstrip("v")))
            publish_release(args.repo, os.path.join(args.dist, "releases", version), version,
                            args.trusted_dir)
            return 0
        version = validate_version(args.version, args.cmd)
        check_tree(args.repo)
        existing = local_versions(args.repo)
        if not (args.no_publish or args.dry_run):
            existing += published_versions(lambda m: print("warning: " + m, file=sys.stderr))
        check_increasing(version, existing)
        if args.cmd == "production":
            check_changelog(args.repo, version)
        key_id, key_dir = pick_key(args)
        release_dir = make_release(args.repo, version, args.envs or DEFAULT_ENVS, key_id, key_dir,
                                   args.passphrase_env, args.trusted_dir, args.dist, args.dry_run)
        if release_dir and not args.no_publish:
            publish_release(args.repo, release_dir, version, args.trusted_dir)
        elif release_dir:
            print("not published (--no-publish). Deploy over the LAN with:\n"
                  "  python3 scripts/fleet_update.py --release-dir %s\n"
                  "publish later with: python3 scripts/release.py publish %s" % (release_dir, version))
        return 0
    except ReleaseError as e:
        print("release refused: %s" % e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
