#pragma once

// SHA-256 of the running firmware image as stored in flash, for /status.
// Computed once on a background task (never the interface task) and cached.
namespace image_digest {

// Idempotent. Hashes the running app partition the first time it is called;
// later calls return immediately. Blocks the caller for a few hundred ms.
void compute_once();

// 64 lowercase hex characters, or nullptr until compute_once() has succeeded.
const char* hex();

}  // namespace image_digest
