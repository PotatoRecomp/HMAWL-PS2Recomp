// The title menu. With a diary on the memory card the arrow starts at Continue: players chose New Game by mistake.
#include "cpu/ee_abi.h"
#include "cpu/ee_ops.h"
#include "kernel/memcard.h"
#include "kernel/runtime.h"

#include <vector>

EE_FUNC(sub_003A8A40) { // lays the title menu out(menu)
    std::vector<ps2::kernel::MemoryCardManager::DirEntry> files;
    if (ctx.rt->memcard && ctx.rt->memcard->get_dir(0, 0, "/BASLUS-21171/BASLUS-21171", 0, 1, files) > 0) {
        ps2::mem::write32(ctx, ctx.gpr[4].u32[0] + 2616, 1); // the arrow's line
    }
    __imp__sub_003A8A40(ctx);
}
