#!/usr/bin/env python3
"""Manage the release signing keys — stdlib + the `openssl` CLI, no pip deps.

Signed releases are verified against a *set* of trusted ECDSA P-256 public keys
that is compiled into the firmware. This tool manages that set and the matching
private keys:

  release-keys/trusted/<key_id>.pem   PUBLIC keys. Committed. This directory IS
                                      the trusted set: one file per trusted key.
  ~/.opensonos/keys/<key_id>.private.pem
                                      PRIVATE keys. Never in the repository.
                                      Passphrase-encrypted (PKCS#8, AES-256).

Commands:
  generate <key_id>     create a keypair; trust its public key
  trust <key_id> <pem>  trust a public key generated elsewhere
  retire <key_id>       stop trusting a key (takes effect on devices only once
                        they install a release built after this)
  list                  show the trusted set and which private keys are here
  check                 prove each local private key matches its trusted public
                        key, and that the set is usable

Changing the trusted set changes nothing on any device until a release built
from it is installed. See docs/release-keys.md for the rotation procedures.

Run:  python3 scripts/release_keys.py <command> ...
"""

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_TRUSTED_DIR = os.path.join(REPO_ROOT, "release-keys", "trusted")
DEFAULT_KEY_DIR = os.path.join(os.path.expanduser("~"), ".opensonos", "keys")
KEY_DIR_ENV = "OPENSONOS_KEY_DIR"

KEY_ID_RE = re.compile(r"^[a-z0-9][a-z0-9-]{0,15}$")
MIN_TRUSTED_KEYS = 2
PRIVATE_SUFFIX = ".private.pem"
PUBLIC_SUFFIX = ".pem"


class KeyError_(Exception):
    """A user-facing failure; main() prints it and exits non-zero."""


# --------------------------------------------------------------------------- #
# openssl plumbing
# --------------------------------------------------------------------------- #

def _openssl(args, stdin=None):
    """Run openssl; return stdout bytes. stdin (bytes) carries key material so
    an unencrypted private key never touches disk. Passphrase prompts go to the
    terminal directly, not through stdin."""
    if shutil.which("openssl") is None:
        raise KeyError_("the `openssl` command was not found on PATH")
    proc = subprocess.run(
        ["openssl"] + args, input=stdin, stdout=subprocess.PIPE, stderr=subprocess.PIPE
    )
    if proc.returncode != 0:
        detail = proc.stderr.decode("utf-8", "replace").strip().splitlines()
        raise KeyError_("openssl %s failed: %s" % (args[0], detail[-1] if detail else "no detail"))
    return proc.stdout


def public_der(public_pem):
    """DER (SubjectPublicKeyInfo) bytes of a PEM public key."""
    return _openssl(["pkey", "-pubin", "-outform", "DER"], stdin=public_pem)


def fingerprint(public_pem):
    """SHA-256 of the DER public key, lowercase hex."""
    return hashlib.sha256(public_der(public_pem)).hexdigest()


def require_p256(public_pem):
    text = _openssl(["pkey", "-pubin", "-text", "-noout"], stdin=public_pem).decode("utf-8", "replace")
    if "prime256v1" not in text and "P-256" not in text:
        raise KeyError_("public key is not ECDSA P-256 (prime256v1)")


def _passphrase_args(direction, env_var):
    """direction is 'in' or 'out'. With no env var, openssl prompts on the tty."""
    if not env_var:
        return []
    if not os.environ.get(env_var):
        raise KeyError_("environment variable %s is empty or unset" % env_var)
    return ["-pass" + direction, "env:" + env_var]


def public_from_private_file(private_path, passphrase_env=None):
    """Derive the public PEM from a private key file (prompts for its passphrase
    unless passphrase_env names a variable holding it)."""
    return _openssl(
        ["pkey", "-in", private_path, "-pubout"] + _passphrase_args("in", passphrase_env)
    )


# --------------------------------------------------------------------------- #
# paths and the trusted set
# --------------------------------------------------------------------------- #

def validate_key_id(key_id):
    if not KEY_ID_RE.match(key_id):
        raise KeyError_(
            "key id %r is invalid: use 1-16 characters of a-z, 0-9 and '-', "
            "starting with a letter or digit" % key_id
        )


def resolve_key_dir(arg):
    return arg or os.environ.get(KEY_DIR_ENV) or DEFAULT_KEY_DIR


def private_path(key_dir, key_id):
    return os.path.join(key_dir, key_id + PRIVATE_SUFFIX)


def public_path(trusted_dir, key_id):
    return os.path.join(trusted_dir, key_id + PUBLIC_SUFFIX)


def trusted_key_ids(trusted_dir):
    if not os.path.isdir(trusted_dir):
        return []
    ids = []
    for name in sorted(os.listdir(trusted_dir)):
        if name.endswith(PUBLIC_SUFFIX) and not name.endswith(PRIVATE_SUFFIX):
            ids.append(name[: -len(PUBLIC_SUFFIX)])
    return ids


def read_bytes(path):
    with open(path, "rb") as f:
        return f.read()


def _inside(path, parent):
    path, parent = os.path.realpath(path), os.path.realpath(parent)
    return path == parent or path.startswith(parent + os.sep)


def _write_private(path, data):
    """Create the file owner-only from the start; never overwrite."""
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "wb") as f:
        f.write(data)


def _find_same_key(trusted_dir, fp, skip_id=None):
    for other in trusted_key_ids(trusted_dir):
        if other != skip_id and fingerprint(read_bytes(public_path(trusted_dir, other))) == fp:
            return other
    return None


# --------------------------------------------------------------------------- #
# commands
# --------------------------------------------------------------------------- #

def generate(key_id, trusted_dir, key_dir, encrypt=True, passphrase_env=None, out=print):
    """Create a keypair: private key into key_dir (encrypted unless encrypt is
    False), public key into the trusted set. Returns the fingerprint."""
    validate_key_id(key_id)
    if _inside(key_dir, REPO_ROOT):
        raise KeyError_("refusing to write a private key inside the repository: %s" % key_dir)
    priv, pub = private_path(key_dir, key_id), public_path(trusted_dir, key_id)
    if os.path.exists(priv):
        raise KeyError_("a private key already exists at %s — not overwriting" % priv)
    if os.path.exists(pub):
        raise KeyError_("key id %r is already trusted (%s) — choose a new id" % (key_id, pub))

    os.makedirs(key_dir, mode=0o700, exist_ok=True)
    os.makedirs(trusted_dir, exist_ok=True)

    # The unencrypted key exists only in this process's memory.
    raw = _openssl([
        "genpkey", "-algorithm", "EC",
        "-pkeyopt", "ec_paramgen_curve:P-256",
        "-pkeyopt", "ec_param_enc:named_curve",
    ])
    public_pem = _openssl(["pkey", "-pubout"], stdin=raw)
    require_p256(public_pem)

    if encrypt:
        if not passphrase_env:
            out("Choose a passphrase for the private key (openssl will ask twice).")
        stored = _openssl(
            ["pkcs8", "-topk8", "-v2", "aes-256-cbc"] + _passphrase_args("out", passphrase_env),
            stdin=raw,
        )
    else:
        stored = _openssl(["pkcs8", "-topk8", "-nocrypt"], stdin=raw)
    del raw

    _write_private(priv, stored)
    with open(pub, "wb") as f:
        f.write(public_pem)

    fp = fingerprint(public_pem)
    out("Created key %r" % key_id)
    out("  private: %s%s" % (priv, "" if encrypt else "   (NOT ENCRYPTED)"))
    out("  public:  %s" % pub)
    out("  sha256:  %s" % fp)
    out("Next: back up the private key offline, then commit the public key.")
    out("Devices trust this key only after they install a release built with it.")
    return fp


def trust(key_id, public_file, trusted_dir, out=print):
    """Add a public key that was generated elsewhere to the trusted set."""
    validate_key_id(key_id)
    data = read_bytes(public_file)
    if b"PRIVATE KEY" in data:
        raise KeyError_("%s contains a PRIVATE key — only public keys go in the repository" % public_file)
    public_pem = _openssl(["pkey", "-pubin"], stdin=data)  # normalises; fails if not a public key
    require_p256(public_pem)
    dest = public_path(trusted_dir, key_id)
    if os.path.exists(dest):
        raise KeyError_("key id %r is already trusted (%s)" % (key_id, dest))
    fp = fingerprint(public_pem)
    same = _find_same_key(trusted_dir, fp)
    if same:
        raise KeyError_("this public key is already trusted as %r" % same)
    os.makedirs(trusted_dir, exist_ok=True)
    with open(dest, "wb") as f:
        f.write(public_pem)
    out("Trusted key %r" % key_id)
    out("  public:  %s" % dest)
    out("  sha256:  %s" % fp)
    return fp


def retire(key_id, trusted_dir, force=False, out=print):
    """Remove a key from the trusted set. The private key file is not touched."""
    validate_key_id(key_id)
    dest = public_path(trusted_dir, key_id)
    if not os.path.exists(dest):
        raise KeyError_("key id %r is not in the trusted set" % key_id)
    remaining = [k for k in trusted_key_ids(trusted_dir) if k != key_id]
    if len(remaining) < MIN_TRUSTED_KEYS and not force:
        raise KeyError_(
            "retiring %r would leave %d trusted key(s); the firmware needs at least %d. "
            "Add the replacement first, or pass --force." % (key_id, len(remaining), MIN_TRUSTED_KEYS)
        )
    os.remove(dest)
    out("Retired key %r from the trusted set. Remaining: %s" % (key_id, ", ".join(remaining) or "(none)"))
    out("Devices keep trusting it until they install a release built after this change.")
    out("Do not sign releases with it from now on. Its private key file was not deleted.")


def list_keys(trusted_dir, key_dir, out=print):
    ids = trusted_key_ids(trusted_dir)
    rows = []
    for key_id in ids:
        fp = fingerprint(read_bytes(public_path(trusted_dir, key_id)))
        have = os.path.exists(private_path(key_dir, key_id))
        rows.append((key_id, fp, have))
        out("%-16s  %s  private key here: %s" % (key_id, fp, "yes" if have else "no"))
    if not ids:
        out("No trusted keys in %s" % trusted_dir)
    elif len(ids) < MIN_TRUSTED_KEYS:
        out("WARNING: only %d trusted key(s); at least %d are required." % (len(ids), MIN_TRUSTED_KEYS))
    return rows


def check(trusted_dir, key_dir, passphrase_env=None, out=print):
    """Return a list of problems (empty means healthy)."""
    problems = []
    ids = trusted_key_ids(trusted_dir)
    if len(ids) < MIN_TRUSTED_KEYS:
        problems.append("only %d trusted key(s); at least %d are required" % (len(ids), MIN_TRUSTED_KEYS))

    seen = {}
    signable = 0
    for key_id in ids:
        pub = read_bytes(public_path(trusted_dir, key_id))
        try:
            if b"PRIVATE KEY" in pub:
                raise KeyError_("file contains a PRIVATE key")
            require_p256(pub)
            fp = fingerprint(pub)
        except KeyError_ as e:
            problems.append("%s: trusted public key is unusable (%s)" % (key_id, e))
            continue
        if fp in seen:
            problems.append("%s: same public key as %s" % (key_id, seen[fp]))
        seen[fp] = key_id

        priv = private_path(key_dir, key_id)
        if not os.path.exists(priv):
            out("%-16s  ok (public only; private key not on this machine)" % key_id)
            continue
        mode = os.stat(priv).st_mode & 0o777
        if mode & 0o077:
            problems.append("%s: private key file is readable by others (mode %o); chmod 600" % (key_id, mode))
        if b"ENCRYPTED" not in read_bytes(priv):
            out("%-16s  note: private key is not passphrase-encrypted" % key_id)
        try:
            if not passphrase_env:
                out("Checking %r (openssl will ask for its passphrase if encrypted)..." % key_id)
            derived = public_from_private_file(priv, passphrase_env)
        except KeyError_ as e:
            problems.append("%s: could not read private key (%s)" % (key_id, e))
            continue
        if fingerprint(derived) != fp:
            problems.append("%s: private key does NOT match the trusted public key" % key_id)
        else:
            signable += 1
            out("%-16s  ok (private key matches)" % key_id)

    if ids and signable == 0:
        out("Note: no usable private key on this machine — releases cannot be signed here.")
    for p in problems:
        out("PROBLEM: " + p)
    if not problems:
        out("Trusted set is healthy: %d key(s)." % len(ids))
    return problems


# --------------------------------------------------------------------------- #
# CLI
# --------------------------------------------------------------------------- #

def build_parser():
    p = argparse.ArgumentParser(description="Manage release signing keys (see docs/release-keys.md).")
    p.add_argument("--trusted-dir", default=DEFAULT_TRUSTED_DIR,
                   help="directory of trusted PUBLIC keys (default: release-keys/trusted)")
    p.add_argument("--key-dir", default=None,
                   help="directory of PRIVATE keys (default: $%s or ~/.opensonos/keys)" % KEY_DIR_ENV)
    sub = p.add_subparsers(dest="command")
    sub.required = True

    g = sub.add_parser("generate", help="create a keypair and trust its public key")
    g.add_argument("key_id")
    g.add_argument("--no-passphrase", action="store_true",
                   help="store the private key unencrypted (bench/testing only)")
    g.add_argument("--passphrase-env", metavar="VAR",
                   help="read the passphrase from this environment variable instead of prompting")

    t = sub.add_parser("trust", help="trust a public key generated elsewhere")
    t.add_argument("key_id")
    t.add_argument("public_pem")

    r = sub.add_parser("retire", help="remove a key from the trusted set")
    r.add_argument("key_id")
    r.add_argument("--force", action="store_true",
                   help="allow the trusted set to drop below %d keys" % MIN_TRUSTED_KEYS)

    sub.add_parser("list", help="show trusted keys and local private keys")

    c = sub.add_parser("check", help="verify private keys match and the set is usable")
    c.add_argument("--passphrase-env", metavar="VAR",
                   help="read the passphrase from this environment variable instead of prompting")
    return p


def main(argv=None):
    args = build_parser().parse_args(argv)
    key_dir = resolve_key_dir(args.key_dir)
    try:
        if args.command == "generate":
            generate(args.key_id, args.trusted_dir, key_dir,
                     encrypt=not args.no_passphrase, passphrase_env=args.passphrase_env)
        elif args.command == "trust":
            trust(args.key_id, args.public_pem, args.trusted_dir)
        elif args.command == "retire":
            retire(args.key_id, args.trusted_dir, force=args.force)
        elif args.command == "list":
            list_keys(args.trusted_dir, key_dir)
        elif args.command == "check":
            return 1 if check(args.trusted_dir, key_dir, passphrase_env=args.passphrase_env) else 0
    except KeyError_ as e:
        print("error: %s" % e, file=sys.stderr)
        return 2
    except OSError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
