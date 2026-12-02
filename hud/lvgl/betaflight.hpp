#pragma once
#include "lvgl.h"
#include <array>
#include <cstddef>
#include <string>
#include <vector>
namespace kestrel_ui {
class BetaflightAtlas {
public:
    explicit BetaflightAtlas(const std::string& path);
    ~BetaflightAtlas();
    BetaflightAtlas(const BetaflightAtlas&) = delete;
    BetaflightAtlas& operator=(const BetaflightAtlas&) = delete;
    bool available() const {return mapping_ != nullptr || !pixels_.empty();}
    void draw(lv_layer_t* layer,const std::array<uint16_t,1060>& grid,int width,int height) const;
private:
    int glyph_width_=36, glyph_height_=54;
    // Read-only mmap of the atlas file when possible: the file lives in the
    // loop-mounted runtime squashfs, so its pages are file-backed and
    // reclaimable under memory pressure instead of 3.8 MiB of anonymous
    // heap. Falls back to the heap read below when mmap is unavailable.
    const void* mapping_=nullptr;
    size_t mapping_size_=0;
    std::vector<uint32_t> pixels_;
    std::array<lv_image_dsc_t,512> glyphs_{};
};
}
