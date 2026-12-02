# Release signing keys

How the keys that sign firmware releases are created, stored, checked and
rotated. The tool is `scripts/release_keys.py` (Python standard library plus the
`openssl` command; no pip packages).

> **Status.** The key tool and this procedure exist now. Embedding the trusted
> set in the firmware, signing in `scripts/release.py`, and verification on the
> device and in `fleet_update.py` are part of the `release-update` change and
> are not built yet. Until they are, generating keys has no effect on any device.

## The model

- A release is accepted only if its manifest is signed by a **trusted key**.
- The trusted keys are a **set of public keys compiled into the firmware**. The
  source of that set is the directory `release-keys/trusted/` — one
  `<key_id>.pem` file per trusted key. Those files are public and are committed.
- **Private keys never enter the repository.** They live in `~/.opensonos/keys/`
  (override with `--key-dir` or `OPENSONOS_KEY_DIR`) as
  `<key_id>.private.pem`, passphrase-encrypted, mode 600. The tool refuses to
  write a private key anywhere inside the repository.
- Because the set is compiled in, **a device's trusted set changes only when it
  installs a release**. Editing `release-keys/trusted/` changes nothing on any
  device by itself. Rotation is therefore always: change the set, cut a release
  signed by a key the fleet *already* trusts, get devices onto it.
- The set always holds **at least two keys** (a primary and a backup), so losing
  or burning one never leaves the fleet without a trusted signer.
- A device refuses lower versions, so a signed update cannot take it back to
  firmware that still trusted a retired key.

Key ids are 1–16 characters of `a-z`, `0-9` and `-` (for example `primary`,
`backup`, `2027a`). An id is never reused for a different key.

## First-time setup

Run these yourself, in your own terminal — private keys and passphrases should
not pass through an AI session or any shared shell history.

```bash
python3 scripts/release_keys.py generate primary
python3 scripts/release_keys.py generate backup
python3 scripts/release_keys.py check
```

`generate` asks for a passphrase (twice) for each key. Use a different
passphrase for the backup key. Then:

1. **Move the backup private key off this machine.** Copy
   `~/.opensonos/keys/backup.private.pem` to offline storage (see below), confirm
   the copy reads back, and delete it from the laptop. The backup key is only
   useful if it does not share the primary's fate.
2. **Back up the primary private key** to a second offline location.
3. **Record the passphrases** in a password manager, separately from the key
   files.
4. **Commit the public keys**: `git add release-keys/trusted/` and commit.
5. Note the two `sha256` fingerprints the tool printed somewhere outside the
   repository. They let you confirm later that the committed public keys have
   not been swapped.

## Storing private keys

| Key | Where it lives | Notes |
|---|---|---|
| Primary | `~/.opensonos/keys/` on the release machine, plus one offline copy | Encrypted with a passphrase. Used for every normal release. |
| Backup | Offline only (encrypted USB stick, or printed/paper backup in a safe place) | Not on the release machine. Used only for emergency rotation. |

Never put a private key or passphrase in the repository, in CI secrets, in a
cloud drive that syncs automatically, or in a chat or issue.

## Day-to-day commands

```bash
python3 scripts/release_keys.py list     # trusted set, fingerprints, which private keys are on this machine
python3 scripts/release_keys.py check    # each local private key matches its trusted public key; set is usable
```

`check` exits non-zero and prints `PROBLEM:` lines when something is wrong: fewer
than two trusted keys, a private key that does not match its public key, a
private key file readable by other users, a private key accidentally placed in
`release-keys/trusted/`, or a wrong passphrase. Run it before cutting a release.

## Routine rotation (planned replacement of a key)

Two releases, so a device that skips one can still cross over.

1. **Add the new key.**
   ```bash
   python3 scripts/release_keys.py generate 2027a
   python3 scripts/release_keys.py check
   git add release-keys/trusted/ && git commit
   ```
2. **Cut release N**, signed by the **old** key. Its firmware trusts old + backup
   + new. Deploy it (online and/or LAN) and wait until the fleet is on it —
   `fleet_update.py` discovery shows each controller's version.
3. **Retire the old key.**
   ```bash
   python3 scripts/release_keys.py retire primary
   git add -A release-keys/trusted/ && git commit
   ```
4. **Cut release N+1**, signed by the **new** key. Devices that install it no
   longer trust the old key.
5. From step 3 on, never sign with the old key. Once the fleet is on N+1,
   destroy the old private key and its backups.

A device still on a release older than N does not trust the new key and cannot
take N+1 by signature. Bring it up with release N first (it is still validly
signed by a key that device trusts), then N+1.

The backup key is rotated the same way; do not rotate both in the same release.

## Emergency rotation (a private key is compromised or suspected)

Speed matters: whoever holds the key can sign a release your devices will
accept, though they would also need to deliver it — by controlling the GitHub
repository, or by being on a device's LAN with its OTA password.

1. Stop using the compromised key immediately.
2. Fetch the **backup** private key from offline storage.
3. Replace the compromised key in the set:
   ```bash
   python3 scripts/release_keys.py generate 2027b          # the new primary
   python3 scripts/release_keys.py retire primary
   python3 scripts/release_keys.py check
   git add -A release-keys/trusted/ && git commit
   ```
4. Cut a release **signed by the backup key**. Its firmware trusts backup + new
   and no longer trusts the compromised key.
5. Push it to every device you can reach over the LAN straight away rather than
   waiting for the daily online check, and publish it for the rest.
6. Return the backup key to offline storage. Later, rotate the backup key too
   (routine procedure) if it was exposed while in use.
7. If the GitHub account or repository may also be compromised, secure those
   first — a release signed with a stolen key is only dangerous once delivered.

Devices that have not installed the emergency release still trust the
compromised key. Devices with Online Updates off, or that are offline, stay
exposed until they are updated over the LAN.

## A private key is lost (not compromised)

- **Primary lost, backup available:** follow the emergency procedure, signing
  with the backup. There is no urgency, since nobody else holds the lost key.
- **Backup lost, primary available:** routine rotation of the backup — generate
  a new backup, release, retire the old one, release.
- **Every trusted private key lost:** no signed release can be accepted by the
  fleet. Recovery is per device over the LAN: generate new keys, build firmware
  that trusts them, and push it with the unsigned override
  (`fleet_update.py --unsigned`, OTA password required). Devices that cannot be
  reached on a LAN need a USB flash. This is the scenario the two-key rule and
  offline backups exist to prevent.

## Adding a key generated on another machine

If a key is generated elsewhere (for example the backup key, created on an
offline machine), bring over only its **public** key and trust it:

```bash
python3 scripts/release_keys.py trust backup /path/to/backup-public.pem
```

The tool refuses a file containing a private key, a key that is not ECDSA
P-256, an id already in use, and a public key already trusted under another id.

## Technical details

- Algorithm: ECDSA over NIST P-256 (`prime256v1`) with SHA-256.
- Private key file: PKCS#8 PEM, encrypted with AES-256-CBC (PBES2) under the
  passphrase. `--no-passphrase` exists for bench and test keys only.
- Public key file: SubjectPublicKeyInfo PEM.
- Fingerprint: SHA-256 of the DER-encoded public key, lowercase hex.
- During generation the unencrypted private key exists only in the tool's memory
  and in pipes to `openssl`; it is never written to disk unencrypted.
- Tests: `python3 scripts/test_release_keys.py` (throwaway keys in a temporary
  directory; never touches the real key directory).
