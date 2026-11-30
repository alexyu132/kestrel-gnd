#include "platform/backlight.hpp"
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <unistd.h>

namespace platform {
namespace {
bool read_int(const std::string& path, int& value) {
    std::ifstream f(path);
    return bool(f >> value);
}
}

Backlight::Backlight(const char* dir) : dir_(dir ? dir : "") {
    if (dir_.empty()) return;
    int max = 0;
    if (!read_int(dir_ + "/max_brightness", max) || max <= 0) return;
    if (access((dir_ + "/brightness").c_str(), W_OK)) return;
    max_ = max;
    if (!refresh()) max_ = 0;
}

bool Backlight::refresh() {
    int raw = 0;
    if (!available() || !read_int(dir_ + "/brightness", raw)) return false;
    raw_ = raw;
    return true;
}

bool Backlight::set_percent(int percent) {
    if (!available()) return false;
    const std::string value = std::to_string(backlight_raw(percent, max_)) + "\n";
    const int fd = open((dir_ + "/brightness").c_str(), O_WRONLY | O_CLOEXEC);
    if (fd < 0) return false;
    ssize_t n;
    do n = write(fd, value.data(), value.size()); while (n < 0 && errno == EINTR);
    close(fd);
    return n == ssize_t(value.size()) && refresh();
}

}  // namespace platform
