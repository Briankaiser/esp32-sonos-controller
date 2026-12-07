#pragma once

#include "../installer.h"

namespace release {

// FlashSink backed by the Arduino `Update` class: writes into the inactive OTA
// slot and, on end(), marks it as the next boot partition.
class UpdateSink : public FlashSink {
public:
    size_t slot_size() override;
    bool   begin(size_t total_bytes) override;
    bool   write(const uint8_t* data, size_t len) override;
    bool   end() override;
    void   abort() override;

private:
    void   unlock();
    bool   held_ = false;   // this sink owns the install lock
};

}  // namespace release
