#include "base/video_pool.hpp"

#include <cstdio>
#include <cstdlib>
#include <sys/mman.h>
#include <unistd.h>
#include <cstdint>

namespace video_pool {

bus::PicturePool& get() {
    // Never freed (see the header). Reserved, not committed: a buffer only
    // takes memory as far as the largest picture written into it.
    static bus::PicturePool* pool = [] {
        const size_t bytes = (size_t)kPictures * kCapacity;
        void* mem = mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (mem == MAP_FAILED) {
            perror("video_pool: mmap");
            abort();
        }
        return new bus::PicturePool((uint8_t*)mem, kPictures, kCapacity, 0);
    }();
    return *pool;
}

int trim(int keep) {
    static const size_t page = size_t(sysconf(_SC_PAGESIZE));
    return get().each_idle_used(keep, [](uint8_t* base, size_t bytes) {
        // Whole pages inside the buffer only: its neighbours are not ours.
        const uintptr_t start = (uintptr_t(base) + page - 1) & ~(page - 1);
        const uintptr_t end = (uintptr_t(base) + bytes) & ~(page - 1);
        if (end > start) madvise(reinterpret_cast<void*>(start), end - start, MADV_DONTNEED);
    });
}

}  // namespace video_pool
