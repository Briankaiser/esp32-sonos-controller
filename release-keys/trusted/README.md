# Trusted release keys

Each `<key_id>.pem` file here is a **public** key that firmware built from this
tree trusts for release signatures. This directory is the trusted set.

- Only public keys belong here. Private keys never enter the repository.
- Do not add or remove files by hand; use `scripts/release_keys.py`.
- A change here reaches a device only when it installs a release built from it.

See [`docs/release-keys.md`](../../docs/release-keys.md).
