#pragma once

#include "ext4_disk.hpp"

namespace astia::ext4 {
    /// True when the superblock's default directory hash version is one this
    /// module can reproduce byte-for-byte.
    bool directory_hash_supported(const volume& v);

    /// ext4fs_dirhash() equivalent for the superblock's default hash version
    /// and seed.  Returns 0 when the version is unsupported.
    u32 directory_hash(const volume& v, const char* name, u32 length);
} // namespace astia::ext4
