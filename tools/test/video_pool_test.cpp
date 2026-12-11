// The radio's picture pool hands back to the kernel the pages of buffers a
// stall filled, once free again; the first few, which steady video cycles
// through, and any still held keep theirs.
#include "base/video_pool.hpp"
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>

static void check(bool ok, const char* what) { if (!ok) throw std::runtime_error(what); }
static size_t resident(const uint8_t* p, size_t bytes) {
    const size_t page = size_t(sysconf(_SC_PAGESIZE));
    std::vector<unsigned char> v((bytes + page - 1) / page);
    if (mincore(const_cast<uint8_t*>(p), bytes, v.data())) throw std::runtime_error("mincore");
    size_t n = 0;
    for (auto c : v) n += c & 1;
    return n * page;
}
int main() {
    try {
        auto& pool = video_pool::get();
        constexpr size_t kPicture = 512 * 1024;
        // A stall: twenty pictures held at once, each written.
        std::vector<bus::PictureRef> held;
        for (int i = 0; i < 20; ++i) {
            auto r = pool.acquire();
            check(bool(r), "the pool ran out");
            std::memset(r->data(), 0x5a, kPicture);
            held.push_back(std::move(r));
        }
        const uint8_t* high = held[15]->data();
        const uint8_t* low = held[3]->data();
        // One still held while the rest are let go.
        bus::PictureRef kept = std::move(held[12]);
        const uint8_t* busy = kept->data();
        held.clear();
        check(resident(high, kPicture) == kPicture, "a written picture was not resident to start with");
        const int emptied = video_pool::trim(8);
        std::printf("trim emptied %d buffers; resident: low %zu, high %zu, held %zu bytes\n", emptied,
                    resident(low, kPicture), resident(high, kPicture), resident(busy, kPicture));
        check(emptied == 11, "trim did not empty exactly the free buffers from the eighth on");
        check(resident(high, kPicture) == 0, "a free buffer past the first eight kept its pages");
        check(resident(low, kPicture) == kPicture, "one of the first eight lost its pages");
        check(resident(busy, kPicture) == kPicture && busy[0] == 0x5a, "a held picture was emptied");
        check(video_pool::trim(8) == 0, "a buffer not used since was emptied again");
        kept.reset();
        check(video_pool::trim(8) == 1, "the picture let go last was not emptied");
        std::puts("OK");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
}
