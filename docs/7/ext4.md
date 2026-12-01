# ext4(7)

## NAME

`ext4 - loadable read-write ext-family filesystem module`

## Boundary

ext4 is a loadable ET_REL module under `kernel/modules/ext4/`, not part of the kernel
image. `kernel/modules/ext4/CMakeLists.txt` compiles each source with the kernel's C++
ABI: `-ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics
-mgeneral-regs-only -fno-use-cxa-atexit -DASTIA_MODULE_ET_REL=1`, together with
`-mcmodel=large` and `-mno-red-zone`, then links the objects with `ld -r` into
`ext4.km`. The loader takes it from `mod/ext4.km`. The `mod` init step depends
on `boot_info`, `interrupts` and `fs`, so boot modules are loaded after the
filesystem registry is ready.

`module_main()` calls `register_filesystem()`, which registers one static
`fs::filesystem` factory through the public `fs::filesystem` / `fs::mount`
interfaces in `<astia/fs/filesystem.hpp>` (first-class VFS headers moved out of
`src/fs`) using `fs::register_type()`. The factory reports the name `ext4`,
constructs an `ext4::mount` for a source path, and owns and destroys its
mounts. A
`[[gnu::destructor]]` calls `unregister_filesystem()` before unload. If
`fs::unregister_type()` fails with `-EBUSY` because a mount or an in-flight
registry operation still references the type, the module logs the failure and
calls `astia::module::make_resident()`, so the loader cannot unmap code or
vtables that a live mount still points at.

## Layers

- `reader` is the original read-only parser: bounded callback I/O,
  superblock and feature validation, group descriptors, inodes, extent trees,
  classic and indexed directory entries, and regular-file reads. The mount does
  not use it; it is retained for pure host unit tests.
- `volume` (`disk.*`) owns superblock and group-descriptor parsing, inode
  records, sector/block I/O, the metadata_csum seed and verification, and the
  journal hooks. It is the only path the mount uses to reach the device.
- `space` allocates and frees blocks and inodes through the group bitmaps and
  keeps the descriptor and superblock counters in step.
- `extent` maps logical blocks through the extent B-tree, allocates and grows
  trees, splits leaf and index nodes, and truncates or frees extents. Inodes
  without the extents flag are dispatched to `indirect`.
- `indirect` maps, allocates, truncates and frees legacy (ext2/ext3) inodes:
  12 direct pointers plus single, double and triple indirect trees, with
  block-size-derived pointer fan-out and bounds/overflow validation. It
  allocates zeroed pointer blocks and data blocks from `space`, journals the
  metadata writes, updates `i_blocks` per block, and prunes empty pointer
  blocks on truncate. Pointer values remain 32-bit.
- `directory` iterates and searches dirents, creates and removes entries,
  maintains `.` and `..`, searches indexed directories through the HTree
  (probing the hashed tree and falling back to a linear scan), maintains HTree
  indexes on insertion (hash probe, leaf split, interior-node split, root
  growth and `dx_tail` checksums), spills entries into new blocks for linear
  directories, and writes checksum tails on metadata_csum directories.
  `set_parent` rewrites the `..` record in place whether the directory is an
  HTree root or a linear directory whose `..` was split by an insertion.
- `journal` implements JBD2 open, replay, checksum upgrade, transactions, and
  checkpointing.
- `mount` and `file` are the VFS adapter: open/create, read/write,
  mkdir/rmdir, unlink, rename, link, symlink/readlink, chmod/chown/touch,
  truncate, directory enumeration, stat metadata, and sync, with POSIX
  deferred-free semantics and a bounded table of 64 open inodes. `rename`
  inserts and replaces names in HTree-indexed parents through `directory::add`
  and `directory::remove`, and `node_path` walks the directory tree from inode
  2 with a bounded depth and entry budget, so `openat` through a renamed
  directory descriptor and `getcwd`/`fchdir` resolve mount-relative paths.
  A rename is one journal transaction on a journaled mount: the mount defers
  journal auto-commit for its whole body, so a change that cannot fit fails
  the metadata write and aborts the transaction instead of committing the
  destination insert and the source removal separately. Replacing an empty
  directory deletes it, so the shared parent loses exactly one link whether
  the rename stays in that parent or crosses to it.

## On-disk guarantees

Files and directories are extent-mapped on an extents filesystem, while legacy
indirect-block inodes (12 direct pointers plus single, double and triple
indirect trees) are fully writable too: allocation grows a direct pointer or a
single/double/triple tree by allocating zeroed pointer blocks and data blocks
from the group bitmaps, and truncate frees data blocks at and beyond the new
size, reclaims pointer blocks whose entries all become zero, and decrements
`i_blocks` for every freed block. An allocation records whether the new
block's pointer has been written to a pointer block or the inode before a
later write fails: an unpublished block is freed and `i_blocks` rolled back,
while a published block is never freed and the mount fails stop for `e2fsck`.
Truncate clears and writes the parent pointer (or the inode itself) before it
frees any child, so a failed parent write cannot leave a reachable pointer to
a freed block. A filesystem without the extents feature
(ext2/ext3) mounts read-write when `filetype` is present; ext3 replays and
attaches its journal, ext2 has no journal and writes metadata directly with the
weaker crash semantics that implies. A device write failure is fail-stop: the
volume records it and refuses all later writes, commits and syncs with `-EIO`
while reads continue. A journaled transaction is then aborted or replayed on
the next mount; an ext2 image has no rollback path, so an interrupted update is
left for `e2fsck`, exactly as ext2 itself leaves it, and the mount stops
writing immediately to bound the damage. A rename is a single journal
transaction: `mount::rename` holds a deferred-commit guard, so `journal::stage`
returns failure instead of auto-committing when the tag buffer or journal ring
cannot take another block. The rename then returns the error and
`mount::finish` aborts the still-open transaction, so no part of the rename
reaches its home block; `finish(0)` commits normally while the guard is held.
Every other writer keeps the unguarded auto-commit behaviour. On a
non-journaled image there is no transaction to abort and an interrupted rename
is left for `e2fsck` like any other failed metadata write. Bigalloc filesystems
accept
`RO_COMPAT_BIGALLOC` and mount read-write after the journal is replayed when
the device is writable; `s_log_cluster_size` must not be smaller than
`s_log_block_size`, the cluster ratio must not exceed 2^16,
`s_blocks_per_group` must be an exact multiple of that ratio, and
`s_clusters_per_group` must equal `s_blocks_per_group / ratio`. Space is
cluster-granular: one block-bitmap bit and its `s_clusters_per_group / 8`-byte
checksum cover a cluster, group descriptors count free clusters while the
superblock keeps its free count in blocks (clusters × ratio), and a lazy
`BLOCK_UNINIT` group is rebuilt in cluster units. The extent tree is still
block-unit on disk (cluster-unit extents never landed in ext4), so reads reuse
the existing block mapper unchanged and writes store exact, contiguously
merged block lengths. `i_blocks` charges one whole cluster per cluster the
inode touches, extent-tree nodes included; a truncate frees only whole
clusters and keeps the partial tail cluster allocated and charged. An indirect
inode cannot describe cluster ownership, so a write or free through one is
refused on a bigalloc volume. A filesystem without `filetype` stays read-only.

Inline-data filesystems (`INCOMPAT_INLINE_DATA`) are read-write when
`filetype` and `extents` are present (without `extents` the mount stays
read-only, because de-inlining needs an extent root). A regular file keeps the
first 60 bytes of its contents in `i_block` and the remainder in the
inode-body extended attribute `system.data`; a directory keeps its parent inode
in `i_block[0]` and its entries in the following 56 bytes, with a second
dirent region in `system.data`. The inode-body attribute header starts at
`128 + i_extra_isize` (magic `0xEA020000`), the matching entry must be
in-inode (`e_value_inum == 0`), and its offsets are relative to the first
entry. Reads, lookups, iteration and `i_block[0]` parent reads use only those
regions and never the extent mapper.

The first mutation of an inline inode de-inlines it inside the caller's
journal transaction, before the normal extent and directory paths run.
`mount::deinline` copies a file's `min(i_size, 60)` `i_block` bytes and the
`system.data` tail into a block-size scratch, clears `INLINE_DATA`, writes an
empty extent root and allocates logical block 0, then writes the scratch block
back; `i_size` is unchanged and the stale `system.data` entry remains as an
ordinary xattr (`e2fsck -fn` accepts it). A directory collects its entries from
both inline regions into a bounded buffer, keeps `i_block[0]` as the parent,
and materialises `.`, `..` and the collected names into a classic dirent block
through the existing insertion and checksum helpers before using the linear
directory path. A directory moved across parents keeps its inline entries and
only rewrites `i_block[0]`; the destination parent is de-inlined so the name can
be inserted. Truncating an inline file to zero drops the inline payload for an
empty extent tree (no block is allocated), because e2fsprogs rejects a
zero-length inode that still carries `INLINE_DATA`; a non-zero truncate, any
write, and every directory mutation first de-inlines
the affected inode or parent. Inline nodes own no data blocks, so
`extent::free_all` treats them as empty when they are deleted.

Meta-block-group filesystems (`INCOMPAT_META_BG`) are fully writable. The
descriptor block for index `i = group / (block_size / desc_size)` is the normal
contiguous block (`s_first_data_block + 1 + i`) while
`i < s_first_meta_bg`, and otherwise the first block of group
`i * desc_per_block` plus one when that group has a backup superblock, matching
Linux `descriptor_loc` and e2fsprogs `ext2fs_descriptor_block_loc2`. The
descriptor copy inside the block is at `(group % desc_per_block) *
desc_size`. Meta groups keep copies in their first, second and last block
groups, so a rebuilt `BLOCK_UNINIT` bitmap marks the backup superblock and the
descriptor copy, and `free_block` refuses both. `s_first_meta_bg` is rejected
when it exceeds the descriptor block count, and all descriptor blocks are
bounds-checked against `s_blocks_count` and the device size before the volume
opens. `mke2fs` enables the layout only with `resize_inode` disabled
(`-O meta_bg,^resize_inode`).

Block sizes of 1, 2 and 4 KiB are accepted; inode sizes 128 through 512;
descriptor sizes 32 or 64; revision level must be 1 and `first_data_block` must
match the block size. With metadata_csum, checksum type 1 (CRC32C) is required.

The metadata_csum path verifies and writes the superblock checksum, group
descriptor checksums, block and inode bitmap checksums, inode checksums, extent
node checksums, and the 12-byte directory tail (or `dx_tail` for indexed
directories). Superblock free counters and state are written with each
committed transaction. File data is written to its home block
before the metadata transaction commits, giving ordered-data semantics.

Inode timestamps use the ext4 extra-nanosecond encoding: the base 32-bit field
keeps the low seconds and its `*_extra` word carries the nanoseconds and the
two high epoch bits. `atime`, `mtime`, `ctime` and `crtime` are all recorded;
the extra fields are written only when `128 + extra_isize` covers them, so
128-byte inodes fall back to whole seconds. A read-write mount increments
`s_mnt_count` (wrapping at `s_max_mnt_count` or the 16-bit limit), stamps
`s_mtime`/`s_wtime` and writes the superblock before user work starts. Unmount
writes the clean `s_state` and a fresh `s_wtime` after the final commit.
`s_kbytes_written` is increased by the block size in KiB for every filesystem
block written to its home location, saturating at the field width.

## Multi-mount protection

`INCOMPAT_MMP` filesystems are accepted. A read-write mount reads
`s_mmp_block`, requires the MMP magic and (with metadata_csum) the CRC32C
checksum, takes over a `CLEAN` sequence, and refuses a block whose `FSCK`
sequence or whose timestamp/check interval still marks an active writer.
Without a wall clock a non-CLEAN sequence is always active. The mount writes a
new sequence below `EXT4_MMP_SEQ_FSCK`, its time, the `astia`/`ext4` node and
device names and `s_mmp_update_interval` (5 s when zero), then syncs that home
block directly instead of journaling it. Each successful commit/sync rewrites
the block with an incremented sequence and a new time once half the interval
has elapsed; there is no idle timer because the module owns no scheduler timer,
so activity-based refresh is the bounded implementation. Unmount writes
`CLEAN` with the current time and checksum. A read-only source skips
acquisition and mounts read-only, an MMP filesystem that falls back to
read-only releases the block, and `s_mmp_block` outside
`[s_first_data_block, s_blocks_count)` or past the device is rejected.

## Journaling

Read-write mounts use the in-filesystem JBD2 journal. The journal must have a
v2 superblock; v1 journals are refused. CRC32C checksums are supported for v2
and v3 tags, commit blocks and descriptor tails. Replay parses revoke blocks,
honours the `ESCAPE` flag for metadata blocks that begin with the journal magic,
and tracks sequence numbers and ring wrap. A journal with fast commit, unknown
incompatible bits, or any compat/ro-compat bits is unsupported.

Each VFS mutation stages its metadata in one transaction that is checkpointed
at `finish()`; the journal superblock is published before the home blocks are
checkpointed, so a power loss during checkpoint leaves a replayable
transaction. A transaction begins by setting the filesystem `needs_recovery`
flag (`INCOMPAT_RECOVER`) and writing the superblock; a successful commit
checkpoints the staged blocks, clears the flag and sets the superblock state to
clean. File data is written before the metadata commit, and there is no
explicit cache-flush primitive, so the module assumes durable synchronous
writes; a single operation may span multiple transactions if it exceeds the
48-tag staging bound, and partial progress is preserved.
Replay runs before the mount is usable. A journal without checksum features is
upgraded to `CSUM_V3` on the first read-write mount; if that upgrade fails, the
mount falls back to read-only. An unsupported journal also mounts read-only,
but a dirty journal on a read-only source refuses to mount. The ext3 journal
inode is indirect-block mapped, so replay reads it through the legacy mapper;
an ext3 filesystem then attaches the journal and writes are journaled like
ext4. Images without a journal (ext2) remain writable through the direct block
path.

## Supported and refused features

`volume::open()` accepts the incompatible features `filetype`, `recover`,
`extents`, `64bit`, `csum_seed`, `largedir`, `mmp` and `flex_bg`, and the
read-only-compatible features `sparse_super`, `large_file`, `huge_file`,
`gdt_csum`, `dir_nlink`, `extra_isize`, `quota`, `metadata_csum`, `project`,
`verity` and `orphan_present`.
Compat features are not refused; `sparse_super2` is honoured when picking
backup superblock/GDT locations for lazy group initialisation. `csum_seed`
requires `metadata_csum`, as does `gdt_csum`; `metadata_csum`
requires checksum type 1. The `64bit` bit requires 64-byte group descriptors,
which are parsed and checksummed in full. Block numbers, byte offsets, group
counts and descriptor offsets are 64-bit throughout, so volumes with more than
2^32 blocks (larger than 16 TiB at 4 KiB blocks) and block numbers above
2^32 are addressed and allocated directly; only the legacy indirect-block
inode format remains limited to 32-bit block pointers. Groups that `mke2fs`
left lazy-initialised (`BLOCK_UNINIT` / `INODE_UNINIT`) are initialised on
first allocation: the block bitmap is rebuilt from the group's metadata
(bitmaps, inode table, superblock/GDT backups and padding), free counters are
recomputed for that group and adjusted in the superblock, and the inode table
and inode bitmap are zeroed before use. A group whose geometry makes
initialisation ambiguous is skipped rather than allocated from garbage.

`orphan_present` is accepted: the
orphan list and orphan file are processed before a read-write mount becomes
usable, and the bit is cleared on success. An inode unlinked while still open
is registered in the orphan file (or legacy list) before `links_count` reaches
zero, so a crash before the final close is reclaimed at the next mount instead
of leaking until fsck.

`quota`, `project` and `verity` are accepted without forcing a read-only
mount. Quota usage is reconciled from the inode table when a writable mount is
destroyed and after journal replay on a recovered mount; the quota files are
not updated while mounted, so an unclean shutdown is reconciled on the next
mount or by `e2fsck`. Reconciliation preserves user/group/project limits and
grace times, includes the quota files' own `i_blocks`, and leaves the quota
inodes fsck-clean. Quota enforcement and limit changes are not implemented.
At most 1024 distinct ids per quota type are reconciled; a failed
reconciliation aborts its transaction and leaves the filesystem dirty so the
next mount retries. Verity metadata and its Merkle tree live in data blocks past EOF and are
neither maintained nor verified, so reads of a verity inode are unverified.
Content changes (`write`, `truncate`, an `O_TRUNC` open) are refused with
`-EPERM` when the inode carries `EXT4_VERITY_FL` (`0x00100000` in `i_flags`),
because the module cannot maintain the tree. Metadata operations (`unlink`,
`rename`, `link`, `chmod`, `chown`) remain allowed. `i_projid` is preserved
because inode writes store the whole raw inode record, so project ids are
carried through create, chmod/chown, rename and truncate unchanged; new inodes
start with project id 0.

Everything else is refused at open: encryption, external journal devices,
unknown feature bits, and the read-only flag. Bigalloc mounts read-write when
`filetype` and `extents` are present, with the cluster-granular allocation
described above; inline data mounts read-write when `filetype` and `extents` are
present. A filesystem
without `extents` (ext2/ext3) is accepted read-write when `filetype` is
present; a filesystem without `filetype` mounts read-only.
The mount additionally rejects images with blocks beyond the source device, or
with a non-directory root.

HTree directories are searched and mutated through the index, and enumerated
linearly. Inserting a name computes the superblock's directory hash (legacy,
half-MD4 or TEA, signed or unsigned), probes the `dx_root`/`dx_node` tree by
binary search, and inserts into the selected leaf. A full leaf is split by
hash, the upper half moved to a freshly allocated block, and
`{first_hash_of_new_block, new_block}` inserted in the parent; a full interior
node splits the same way and propagates upward, and a full root grows one level
by moving its entries into a new `dx_node`. A split writes the new leaf/node,
then updates the parent index. A failure before the parent update frees the
new block through the allocator and fails stop; a failure after it never frees
and also fails stop, so a non-journaled image may hold duplicate or partially
split entries for fsck and is never silently reused. Journaled volumes stage
the sequence and apply it atomically. Each rewritten
index block gets a recomputed 8-byte `dx_tail` checksum over the inode number,
generation, the used entries, and the zeroed tail; leaf blocks keep the 12-byte
dirent tail.
Unsupported hash versions (SipHash, which needs the fscrypt directory key) and
unsatisfiable structural invariants return a negative errno so the transaction
aborts instead of writing a partially updated tree. Name lookup reuses that
probe, scans the selected leaf, and also scans the following leaf when the
hash equals the following index entry's separator (a split collision range);
a miss, an unsupported hash, or a bad probe result falls back to the linear
block scan. Rename into an indexed parent reuses the insertion path: the
destination name is removed first (and restored on failure), the source name is
inserted by hash, and moving a directory rewrites its `..` and both parents'
link counts. A linear directory's `..` record can have been split by an earlier
insertion, so `set_parent` matches the fixed dirent instead of assuming the
record spans the block. Enumeration and removal stay linear. Root growth is
implemented but no fixture forces it. Inline-data files and directories are
read-write (the first mutation de-inlines them), and the inode-body
`system.data` attribute is read; there is no VFS xattr/ACL surface and no
encryption or case folding.

## Concurrency and lifetime

Each mount has one `core::spinlock` that serialises metadata mutation. Block
I/O is coroutine-based: `volume` read/write paths `co_await` the device seam,
file data paths await them directly without holding the mount lock, and the
synchronous VFS metadata entry points drive the coroutine with a bounded
service pump that calls the source device's `service_ready()`. Metadata
critical sections (extent mapping/allocation and inode updates) stay short and
are released before device awaits, so a device whose completion needs the
scheduler still works through the pump. Mounts and open files pin the type and
module through the registry's existing active-operation and mount counters,
which is what makes unregister return `-EBUSY` while they are live. The
deferred-free table holds at most 64 open inodes; opening another inode when it
is full fails.

## Testing

- `astia_ext4_test` and `ext4_unit` build the reader/disk parser test through
  the kernel test harness and the module's standalone host harness.
- `astia_ext4_real_test` reads a checked `mkfs.ext4` image
  (`ext4-metadata-csum.img`) through the parser.
- `ext4_disk_test` runs the volume layer against an `mke2fs` fixture. Its
  `fail` failure-injection phase performs one successful write, fails the next
  device write, and asserts the fail-stop contract: `volume::failed()` is set,
  reads continue, and every later `write_block`, `write_bytes`,
  `write_data_block`, `write_home_block`, `sync` and `commit` returns false. A
  second phase fails a pointer-block write during an indirect allocation on a
  small ext2 fixture. Both images are disposable copies and are not checked
  with `e2fsck`; the contract under test is fail-stop, not repair.
- `ext4_extent_test` exercises extent mapping, growth, splitting and truncation
  against a real image.
- `ext4_dir_test` exercises directory iteration, insertion, removal and
  checksum tails.
- `ext4_journal_test` exercises journal open, transaction staging, commit and
  replay. A defer phase stages more distinct blocks than the transaction tag
  capacity with auto-commit deferred: staging fails, the transaction aborts and
  the home blocks are unchanged; without the guard the same sequence
  auto-commits and writes every home block.
- `astia_ext4_vfs_test` registers the module with the kernel VFS and covers
  mount, lookup, readdir, symlink, and journal/read-only handling.
- `astia_ext4_rw_vfs_test` mounts a real `mkfs.ext4` image through the VFS,
  performs create, write, rename, link, symlink, chmod, truncate and removal,
  then remounts. Its CTest entry runs `e2fsck -fn` and `debugfs` assertions on
  the result.
- `ext4_journal_vfs_test` runs the same tool on a journaled fixture in
  `normal`, `crash` (power loss after commit, before checkpoint) and `recover`
  modes, then checks both images with `e2fsck -fn`, `dumpe2fs` and `debugfs`,
  including the replayed 8 KiB file contents.
- `ext4_stock_test` mounts stock `mke2fs` images with 1 KiB and 4 KiB blocks
  and default features through the RW tool, then checks the outputs with
  `e2fsck -fn`, `dumpe2fs` and `debugfs`. It also mounts 16 MiB fixtures made
  with `-O quota`, `-O project` and `-O verity`, verifies the feature bits and
  mounted writes, checks that `i_projid` survives, and verifies that quota
  usage is reconciled at unmount so the outputs stay fsck-clean.
- `ext4_quota_test` reads and rebuilds v2 user, group and project quota files
  directly, then mounts a `-O quota,project` image through the VFS in
  `quota-write` mode, writes/chowns/truncates/unlinks, and requires an
  fsck-clean output with no quota warnings and an unchanged dump after
  `e2fsck -fy`. A crash/recover phase drops a mount without reconciliation,
  replays the journal on the next mount, and checks that reconciliation during
  recovery leaves the image clean.
- `ext4_meta_bg_test` mounts 16 MiB (1 KiB blocks) and 64 MiB (4 KiB blocks)
  `mke2fs -O meta_bg,^resize_inode` fixtures through the RW tool, asserts the
  `meta_bg` feature survives, and checks `e2fsck -fn` and `debugfs`
  `/result/persisted.txt` on the fixture and output. A sparse 1 TiB phase uses
  the sparse-image tool to write and reread `/bigdir/large.txt`, then checks
  the 8192-byte `debugfs` dump and `e2fsck -fn`; it falls back to
  `${TMPDIR:-/tmp}/astia-ext4-meta-bg` when the build filesystem cannot hold
  the image.
- `ext4_big_test` builds a sparse 17 TiB image (`mke2fs -b 4096`), asserts
  that its block count exceeds 2^32 and that `64bit` is present, allocates,
  writes and frees a block in the last group and in a `BLOCK_UNINIT` group
  (forcing lazy block-bitmap initialisation), crosses into an `INODE_UNINIT`
  group, then mounts through the VFS, writes and rereads `/bigdir/large.txt`,
  and checks both phases with `e2fsck -fn` and `debugfs`. The 17 TiB sparse
  file needs tmpfs because the ext4 build filesystem caps files at 16 TiB, so
  the script falls back to `${TMPDIR:-/tmp}/astia-ext4-big` and removes it.
- `ext4_legacy_test` mounts `mke2fs -t ext3`/`-t ext2` images (1 KiB blocks,
  128-byte inodes) read-write through the RW tool in `legacy-rw-read` mode,
  verifies a 200 KiB indirect-block file against its byte pattern, and checks
  both fixture and output with `e2fsck -fn`; an `inline_data` phase reads a
  30-byte inline file, a 100-byte file spanning `i_block` and `system.data`, a
  200-byte file in normal blocks, and inline directories `/inl` and `/dir`,
  then mounts the result read-write in `inline-rw` mode: it overwrites the
  100-byte file with 300 patterned bytes, truncates the 30-byte file to zero
  and rewrites 10 patterned bytes,
  creates and rereads `/inl/new.txt`, appends to `/block.txt` and unlinks
  `/dir/nested.txt`, after which `debugfs` proves the inline flags are gone and
  the sizes/content match while `e2fsck -fn` accepts the image; a
  `inline-truncate-zero` run truncates the inline 100-byte file to zero and
  must leave an fsck-clean image with no inline flag; a third phase
  crafts an indirect ext4 inode with `debugfs` and
  verifies that `legacy-unlink` frees it and leaves a clean image. A verity
  phase sets `EXT4_VERITY_FL` on an inode and asserts that content changes
  return `-EPERM` while reads and metadata operations still work; a lazy
  `BLOCK_UNINIT` phase marks a bigalloc group uninitialised, allocates across
  into it, and checks the rebuilt bitmap, free counters and cleared flag with
  `e2fsck -fn` and `debugfs`.
- `ext4_ext3_rw_test` writes, appends and truncates a 300+100 KiB indirect
  file on a 32 MiB ext3 image, exercises directory mutation, and checks the
  truncated 100 KiB dump with `cmp`, the `Size`, `Block count: 202` and
  `(IND)`/no-`(DIND)` fields from `debugfs stat`, and `e2fsck -fn`. It also
  runs a 16 MiB ext2 create/write/unlink phase with `e2fsck -fn` and a
  crash/recover phase that proves journal replay on the ext3 fixture.
- `ext4_orphan_test` plants an unlinked file on the old orphan list and in the
  orphan file, mounts read-write through the RW tool, and checks with
  `e2fsck -fn`, `dumpe2fs` and `debugfs` that the inode was freed exactly once
  and `orphan_present` was cleared. It also crashes after a deferred unlink,
  verifies `needs_recovery` and `orphan_present`, then recovers and checks that
  the open-unlinked inode was reclaimed with no free-inode leak.
- `ext4_qemu_module_load` boots `astiakrn_module_runtime` with `ext4.km` in
  `mod/` and checks the serial log for a successful load.

The real-image tests are gated on `mkfs.ext4`, `e2fsck` and `debugfs` being
present. The crash mode deliberately leaves `needs_recovery` set, then proves
that a real VFS replay recovers the committed file contents.

## Known gaps

The following need kernel support that the module cannot supply on its own:

| Gap | Why |
| --- | --- |
| xattrs and ACLs | no VFS xattr/ACL syscall surface |
| encryption and case folding | fscrypt keys and keyring |
| external journal | second-device mount option |
| named FIFOs on disk filesystems | the pipe buffer is tmpfs-private |
| SipHash directory hashing (v6) | fscrypt directory key; refused with `-EOPNOTSUPP` |
| legacy indirect inodes above 2^32 | 32-bit on-disk block pointers |
| parallel journal transactions | the journal commits one transaction at a time |

Other gaps:

- HTree enumeration remains a linear scan; lookup and insertion use the index,
  with lookup falling back to the linear scan. Root growth is implemented but
  not exercised by a fixture.
- Inline-data files and directories are read-write: the first mutation
  de-inlines them into normal blocks and leaves the stale `system.data`
  attribute in place.
- ext2 has no journal: an ext3 filesystem gets ordered journaled metadata and
  replay, while an ext2 filesystem writes metadata directly and relies on
  `e2fsck` after an interrupted update.
- External journal devices.
- Parallel journal transactions; the journal commits one transaction at a time.
