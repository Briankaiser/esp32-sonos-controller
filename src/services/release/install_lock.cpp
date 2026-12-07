#include "install_lock.h"

#include <atomic>

namespace release {
namespace install_lock {

static std::atomic<bool> g_held{false};

bool try_acquire() { return !g_held.exchange(true, std::memory_order_acq_rel); }
void release()     { g_held.store(false, std::memory_order_release); }
bool held()        { return g_held.load(std::memory_order_acquire); }

}  // namespace install_lock
}  // namespace release
