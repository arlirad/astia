#pragma once

#include "ext4_disk.hpp"
#include "ext4_space.hpp"

namespace astia::ext4 {
    class indirect {
        public:
        static bool map(volume& v, const inode_record& node, u32 logical,
                        u64& physical);
        static bool free_all(volume& v, space& alloc, inode_record& node);
    };
} // namespace astia::ext4
