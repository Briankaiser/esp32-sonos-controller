#!/usr/bin/env python3
"""Build, sign, parse and verify signed release manifests — stdlib + `openssl`.

Mirrors src/services/release/manifest.{h,cpp}: the device and this module must
accept and refuse exactly the same documents. Document layout:

    opensonos-manifest 1 <key_id> <base64 DER ECDSA P-256/SHA-256 signature>\\n
    {"schema":1,"version":"1.3.0","board":"...","url":"https://...",
     "size":N,"sha256":"<64 lowercase hex>"}

The signature covers the payload: every byte after the first newline, exactly as
published. Verification happens before the payload is parsed.

Used by scripts/release.py (sign + self-check) and scripts/fleet_update.py
(verify before pushing). Private keys are managed by scripts/release_keys.py.
"""

import base64
import binascii
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release_keys as rk

MAX_MANIFEST_BYTES = 4096
MAX_SIGNATURE_BYTES = 80
SCHEMA = 1
MAGIC = "opensonos-manifest 1 "

VERSION_RE = re.compile(r"^v?(0|[1-9]\d{0,8})\.(0|[1-9]\d{0,8})\.(0|[1-9]\d{0,8})(?:-rc\.(0|[1-9]\d{0,8}))?$")
SHA256_RE = re.compile(r"^[0-9a-f]{64}$")


class ManifestError(Exception):
    """The document is malformed or fails a content rule."""


class SignatureError(ManifestError):
    """The signature does not verify, or names an unknown key."""


# --------------------------------------------------------------------------- #
# versions (same rules as src/services/release/version.cpp)
# --------------------------------------------------------------------------- #

def parse_version(s):
    """Returns (major, minor, patch, rc) with rc == -1 for a production release,
    or None when s is not a release version."""
    m = VERSION_RE.match(s or "")
    if not m:
        return None
    major, minor, patch, rc = m.groups()
    return (int(major), int(minor), int(patch), -1 if rc is None else int(rc))


def version_key(v):
    """Sort key: a release candidate orders below its release."""
    major, minor, patch, rc = v
    return (major, minor, patch, 1 if rc < 0 else 0, rc)


def normalize_version(s):
    return s[1:] if s.startswith("v") else s


# --------------------------------------------------------------------------- #
# payload
# --------------------------------------------------------------------------- #

def build_payload(version, board, url, image):
    """Canonical payload bytes for an image. `image` is the firmware bytes."""
    if parse_version(version) is None:
        raise ManifestError("not a release version: %r" % version)
    if not board:
        raise ManifestError("board is empty")
    if not url.startswith("https://"):
        raise ManifestError("url must be https")
    if not image:
        raise ManifestError("image is empty")
    obj = {
        "schema": SCHEMA,
        "version": normalize_version(version),
        "board": board,
        "url": url,
        "size": len(image),
        "sha256": hashlib.sha256(image).hexdigest(),
    }
    return json.dumps(obj, separators=(",", ":"), ensure_ascii=True).encode("ascii")


def _no_duplicates(pairs):
    out = {}
    for k, v in pairs:
        if k in out:
            raise ManifestError("duplicate key %r" % k)
        out[k] = v
    return out


def parse_payload(payload):
    """Validates a payload and returns it as a dict. Same rules as the device."""
    try:
        text = payload.decode("utf-8")
        obj = json.loads(text, object_pairs_hook=_no_duplicates,
                         parse_float=_reject, parse_constant=_reject)
    except (UnicodeDecodeError, ValueError) as e:
        raise ManifestError("payload is not valid JSON: %s" % e)
    if not isinstance(obj, dict):
        raise ManifestError("payload is not an object")
    if "\\" in text:
        raise ManifestError("string escapes are not allowed")
    for k, v in obj.items():
        if isinstance(v, bool) or not isinstance(v, (str, int)):
            raise ManifestError("value of %r must be a string or integer" % k)
        if isinstance(v, int) and not 0 <= v <= 0xFFFFFFFF:
            raise ManifestError("value of %r is out of range" % k)
    for k in ("schema", "version", "board", "url", "size", "sha256"):
        if k not in obj:
            raise ManifestError("missing field %r" % k)
    if obj["schema"] != SCHEMA or not isinstance(obj["schema"], int):
        raise ManifestError("unknown schema %r" % (obj["schema"],))
    if not isinstance(obj["version"], str) or parse_version(obj["version"]) is None:
        raise ManifestError("bad version %r" % (obj["version"],))
    if not isinstance(obj["board"], str) or not obj["board"]:
        raise ManifestError("bad board")
    url = obj["url"]
    if not isinstance(url, str) or not url.startswith("https://") or url[8:9] in ("", "/", "?", "#", ":", "@"):
        raise ManifestError("bad url")
    if not isinstance(obj["size"], int) or obj["size"] <= 0:
        raise ManifestError("bad size")
    if not isinstance(obj["sha256"], str) or not SHA256_RE.match(obj["sha256"]):
        raise ManifestError("bad sha256")
    return obj


def _reject(_x):
    raise ValueError("floats and constants are not allowed")


# --------------------------------------------------------------------------- #
# signing and verifying
# --------------------------------------------------------------------------- #

def sign(payload, private_key_path, key_id, passphrase_env=None):
    """Returns the full signed document (bytes)."""
    rk.validate_key_id(key_id)
    args = ["dgst", "-sha256", "-sign", private_key_path]
    args += rk._passphrase_args("in", passphrase_env)
    try:
        sig = rk._openssl(args, stdin=payload)
    except rk.KeyError_ as e:
        raise ManifestError(str(e))
    header = "%s%s %s\n" % (MAGIC, key_id, base64.b64encode(sig).decode("ascii"))
    doc = header.encode("ascii") + payload
    if len(doc) > MAX_MANIFEST_BYTES:
        raise ManifestError("signed manifest is %d bytes (limit %d)" % (len(doc), MAX_MANIFEST_BYTES))
    return doc


def split_document(doc):
    """Returns (key_id, signature_bytes, payload_bytes) or raises ManifestError."""
    if not doc or len(doc) > MAX_MANIFEST_BYTES:
        raise ManifestError("manifest is empty or larger than %d bytes" % MAX_MANIFEST_BYTES)
    nl = doc.find(b"\n")
    if nl < 0:
        raise ManifestError("no header line")
    try:
        header = doc[:nl].decode("ascii")
    except UnicodeDecodeError:
        raise ManifestError("header is not ASCII")
    if not header.startswith(MAGIC):
        raise ManifestError("bad header")
    rest = header[len(MAGIC):]
    if " " not in rest:
        raise ManifestError("bad header")
    key_id, b64 = rest.split(" ", 1)
    if not re.match(r"^[a-z0-9][a-z0-9-]{0,15}$", key_id):
        raise ManifestError("bad key id")
    if not b64 or len(b64) % 4 != 0 or not re.match(r"^[A-Za-z0-9+/]+={0,2}$", b64):
        raise ManifestError("bad signature encoding")
    try:
        sig = base64.b64decode(b64, validate=True)
    except (binascii.Error, ValueError):
        raise ManifestError("bad signature encoding")
    if not sig or len(sig) > MAX_SIGNATURE_BYTES:
        raise ManifestError("bad signature length")
    payload = doc[nl + 1:]
    if not payload:
        raise ManifestError("empty payload")
    return key_id, sig, payload


def verify_signature(key_id, sig, payload, trusted_dir):
    """True if `sig` verifies over `payload` under the trusted key `key_id`."""
    pub = rk.public_path(trusted_dir, key_id)
    if not os.path.isfile(pub):
        return False
    fd, sig_path = tempfile.mkstemp(prefix="opensonos-sig-")
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(sig)
        proc = subprocess.run(
            ["openssl", "dgst", "-sha256", "-verify", pub, "-signature", sig_path],
            input=payload, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        return proc.returncode == 0
    finally:
        os.unlink(sig_path)


def verify_document(doc, trusted_dir=None):
    """Checks the signature (before parsing the payload), then validates the
    payload. Returns the payload dict. Raises SignatureError or ManifestError."""
    key_id, sig, payload = split_document(doc)
    if not verify_signature(key_id, sig, payload, trusted_dir or rk.DEFAULT_TRUSTED_DIR):
        raise SignatureError("signature does not verify under key %r" % key_id)
    return parse_payload(payload)


def verify_image(manifest, image):
    """Checks an image against a verified manifest dict. Raises ManifestError."""
    if len(image) != manifest["size"]:
        raise ManifestError("image is %d bytes, manifest says %d" % (len(image), manifest["size"]))
    if hashlib.sha256(image).hexdigest() != manifest["sha256"]:
        raise ManifestError("image SHA-256 does not match the manifest")
