#include "ext4_indirect.hpp"

namespace astia::ext4 {
    namespace {
        constexpr u32 direct_blocks  = 12;
        constexpr u32 pointer_blocks = 15;
        constexpr u32 max_levels     = 3;
        constexpr u64 pointer_limit  = 0xFFFFFFFFu;

        bool representable(u64 block) {
            return block <= pointer_limit;
        }

        bool map_node(volume& v, u64 block, u32 level, u32 logical,
                      u64& physical) {
            if (block == 0) {
                physical = 0;

                return true;
            }

            if (!representable(block))
                return false;

            const u64 blocks = v.blocks_count();

            if (level == 0 || block >= blocks)
                return false;

            const u32 pointers = v.block_size() / 4;

            if (pointers == 0)
                return false;

            u8 data[sector_size_max]{};

            if (!v.read_block(block, data))
                return false;

            u64 span = 1;

            for (u32 i = 1; i < level; ++i) {
                if (span > ~u64{0} / pointers)
                    return false;

                span *= pointers;
            }

            const u64 index = logical / span;

            if (index >= pointers)
                return false;

            const u64 child = load32(data + index * 4);

            if (level == 1) {
                if (child >= blocks)
                    return false;

                physical = child;

                return true;
            }

            if (!representable(child))
                return false;

            return map_node(v, child, level - 1,
                            static_cast<u32>(logical % span), physical);
        }

        bool free_tree(volume& v, space& alloc, u64 block, u32 level,
                       u64& freed, u64 sectors_per_block) {
            if (level == 0 || !representable(block) || block >= v.blocks_count())
                return false;

            const u32 pointers = v.block_size() / 4;

            if (pointers == 0)
                return false;

            u8 data[sector_size_max]{};

            if (!v.read_block(block, data))
                return false;

            for (u32 index = 0; index < pointers; ++index) {
                const u64 child = load32(data + index * 4);

                if (child == 0)
                    continue;

                if (!representable(child))
                    return false;

                if (level == 1) {
                    if (!alloc.free_block(child))
                        return false;

                    freed += sectors_per_block;
                }
                else if (!free_tree(v, alloc, child, level - 1, freed,
                                     sectors_per_block)) {
                    return false;
                }
            }

            if (!alloc.free_block(block))
                return false;

            freed += sectors_per_block;

            return true;
        }
    } // namespace

    bool indirect::map(volume& v, const inode_record& node, u32 logical,
                       u64& physical) {
        const u8* area   = node.block_area();
        const u64 blocks = v.blocks_count();

        if (logical < direct_blocks) {
            const u64 direct = load32(area + logical * 4);

            if (direct >= blocks)
                return false;

            physical = direct;

            return true;
        }

        const u32 pointers = v.block_size() / 4;

        if (pointers == 0)
            return false;

        u64 remaining  = logical - direct_blocks;
        const u64 single_span = pointers;

        if (remaining < single_span) {
            return map_node(v, load32(area + direct_blocks * 4), 1,
                            static_cast<u32>(remaining), physical);
        }

        remaining -= single_span;

        const u64 double_span = single_span * pointers;

        if (remaining < double_span) {
            return map_node(v, load32(area + (direct_blocks + 1) * 4), 2,
                            static_cast<u32>(remaining), physical);
        }

        remaining -= double_span;

        const u64 triple_span = double_span * pointers;

        if (remaining < triple_span) {
            return map_node(v, load32(area + (direct_blocks + 2) * 4), 3,
                            static_cast<u32>(remaining), physical);
        }

        return false;
    }

    bool indirect::free_all(volume& v, space& alloc, inode_record& node) {
        const u32 block_size = v.block_size();

        if (block_size == 0 || block_size > sector_size_max ||
            block_size % 4 != 0)
            return false;

        const u64 sectors_per_block = block_size / 512;
        const u8* area              = node.block_area();

        if (node.blocks() != 0) {
            u64 freed = 0;

            for (u32 index = 0; index < direct_blocks; ++index) {
                const u64 block = load32(area + index * 4);

                if (block == 0)
                    continue;

                if (!alloc.free_block(block))
                    return false;

                freed += sectors_per_block;
            }

            for (u32 level = 1; level <= max_levels; ++level) {
                const u64 block =
                    load32(area + (direct_blocks + level - 1) * 4);

                if (block == 0)
                    continue;

                if (!free_tree(v, alloc, block, level, freed,
                               sectors_per_block))
                    return false;
            }

            node.set_blocks(node.blocks() > freed ? node.blocks() - freed : 0);
        }

        for (u32 index = 0; index < pointer_blocks; ++index) {
            store32(node.block_area() + index * 4, 0);
        }

        return true;
    }
} // namespace astia::ext4
