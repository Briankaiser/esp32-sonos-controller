# How to cut a release

One flow, two ways to deliver it. **Make** a release (tag → build every board →
check → sign) into a local directory, then **deploy** that exact directory over the
LAN, **publish** it to GitHub for devices that pull updates, or both. The bytes are
identical either way.

```
scripts/release.py  ──►  dist/releases/<version>/  ──┬──►  fleet_update.py --release-dir   (LAN push)
 tag, build, check,       opensonos-<board>-<v>.bin   │
 sign, self-verify        manifest-<board>.signed     └──►  release.py publish <version>    (GitHub, devices pull)
```

Signing keys, backups and rotation: [release-keys.md](release-keys.md). Updating
controllers over the LAN: [fleet-update.md](fleet-update.md).

## Prerequisites

- At least two trusted public keys in `release-keys/trusted/` (a release build
  refuses fewer) and the matching private key in `~/.opensonos/keys/`.
- Clean checkout of `main` (`git status` empty, `HEAD` on `main`).
- `pio`, `openssl`, and — only to publish — the GitHub CLI `gh` logged in.
- `CHANGELOG.md` has an entry for the version (production releases only).

## Prerelease, then production, on the same commit

```bash
# 1. Cut a release candidate and try it on your own devices
python3 scripts/release.py prerelease 1.4.0-rc.1 --no-publish
python3 scripts/fleet_update.py --release-dir dist/releases/1.4.0-rc.1      # LAN
python3 scripts/release.py publish 1.4.0-rc.1       # moves only the prerelease channel

# 2. When it has soaked, cut the production release from the same commit
python3 scripts/release.py production 1.4.0         # make + publish; moves both channels
```

A production release is a **new build from its own tag**, not a relabelled
candidate — the version is embedded in the image. Versions must strictly increase
per channel; tags look like `v1.4.0` / `v1.4.0-rc.1`.

Set `OPENSONOS_KEY_PASSPHRASE` and pass `--passphrase-env OPENSONOS_KEY_PASSPHRASE`
to avoid the terminal passphrase prompt; otherwise `openssl` asks for it.

## Useful options

| | |
|---|---|
| `--dry-run` | Build, check, sign and verify, then discard the tag and directory. No network. |
| `--no-publish` | Make only. Nothing touches GitHub. |
| `publish <version>` | Upload a release made earlier, unchanged. |
| `--env <name>` | Limit to some boards (repeatable). Default: every board in the matrix. |
| `--key-id <id>` | Which private key signs (default: the only one in the key directory). |

## What the script refuses

A malformed version, a version not above everything already tagged/published on
that channel, a dirty tree or a commit off `main`, a missing changelog entry
(production), any board that fails to build, and any image whose embedded version
or board is wrong or that carries the bench test option. Nothing is published
when any check fails.

## Publishing order

`publish` pushes the tag, creates the GitHub release as a **draft**, re-downloads
every asset and compares digests, publishes it, and only then moves the channel
pointers (`channel-production`, `channel-prerelease`). A pointer therefore never
names a missing or corrupted image. CI (`release.yml`) rebuilds every board from
the tag and records digests; `release.py` compares them and **warns** on a
mismatch or when CI results are not available — it never blocks.

## Working offline

Making a release and deploying it by LAN need no internet: tags are local until
published, and the version-increase check uses local tags (plus published ones when
`gh` can reach GitHub). Publish later from the same directory.

## Deploying

```bash
python3 scripts/fleet_update.py --release-dir dist/releases/1.4.0     # local files, no internet
python3 scripts/fleet_update.py --release 1.4.0                       # download a published release
python3 scripts/fleet_update.py --channel production                  # whatever the channel names now
```

Manifest signatures and image digests are verified on your machine before anything
is sent; each controller receives the image and manifest for its own board.
Controllers running firmware that predates signed uploads are listed as *legacy*
and receive the image alone, which is how an existing fleet crosses over.

## The unsigned override

A bare `.bin` is refused unless you pass `--unsigned`:

```bash
python3 scripts/fleet_update.py --unsigned .pio/build/crowpanel_21_round/firmware.bin
```

The listing says the image is unsigned and the controller skips signature, version
and downgrade checks. Use it for development builds, deliberate downgrades, and
recovery if the signing keys are lost.

## One-time setup (maintainer)

1. Generate and commit the primary and backup public keys — see
   [release-keys.md](release-keys.md).
2. Create the pointer releases `channel-production` and `channel-prerelease`
   (`release.py publish` creates them on first use) and cut the first version tag.

## Bench testing

`pio run -e crowpanel_21_round_bench` builds a firmware that trusts a test CA and
polls a mock server; `scripts/mock_release_server.py` serves good and deliberately
bad releases over TLS (see its docstring). Bench images carry a marker and
`release.py` refuses to release them.
