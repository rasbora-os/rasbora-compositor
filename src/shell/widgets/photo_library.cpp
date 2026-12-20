// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/photo_library.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <utility>

#include "shell/common/file_thread.h"

namespace cutefish::shell {

namespace {

bool isPhoto(const std::filesystem::path &path)
{
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return extension == ".jpg" || extension == ".jpeg" || extension == ".png" || extension == ".webp";
}

struct Loaded {
    std::string path;
    ui::Image image;
};

} // namespace

PhotoLibrary::PhotoLibrary(std::string folder, uint32_t seed)
    : m_folder(std::move(folder))
    , m_random(seed)
{
}

void PhotoLibrary::setFolder(std::string folder)
{
    if (m_folder == folder)
        return;
    m_folder = std::move(folder);
    m_load.cancel();
    m_paths.clear();
    m_scanned = false;
    m_image = {};
    m_shownPath.clear();
    if (m_active)
        scan();
    changed();
}

void PhotoLibrary::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    if (active) {
        scan();
        return;
    }
    m_scan.cancel();
    m_load.cancel();
    m_scanned = false;
    m_paths.clear();
    m_image = {};
    m_shownPath.clear();
}

void PhotoLibrary::next()
{
    if (!m_active || m_scan.isPending())
        return;
    if (m_index + 1 >= m_paths.size()) {
        scan();
        return;
    }
    ++m_index;
    load();
}

void PhotoLibrary::scan()
{
    m_scan = runOnFileThread([folder = m_folder] { return findPhotos(folder); },
                             [this](std::vector<std::string> paths) {
                                 std::shuffle(paths.begin(), paths.end(), m_random);
                                 // A new round does not open on the picture the last one ended on.
                                 if (paths.size() > 1 && paths.front() == m_shownPath)
                                     std::swap(paths.front(), paths.back());
                                 m_paths = std::move(paths);
                                 m_index = 0;
                                 m_failures = 0;
                                 m_scanned = true;
                                 if (m_paths.empty()) {
                                     m_image = {};
                                     m_shownPath.clear();
                                     changed();
                                     return;
                                 }
                                 load();
                             });
}

void PhotoLibrary::load()
{
    const std::string path = m_paths[m_index];
    m_load = runOnFileThread([path] { return Loaded {path, shrunk(ui::Image::fromFile(path), kMaxSide)}; },
                             [this](Loaded loaded) {
                                 if (loaded.image.isNull()) {
                                     if (++m_failures >= m_paths.size()) {
                                         changed();
                                         return;
                                     }
                                     m_index = (m_index + 1) % m_paths.size();
                                     load();
                                     return;
                                 }
                                 m_failures = 0;
                                 m_image = std::move(loaded.image);
                                 m_shownPath = std::move(loaded.path);
                                 changed();
                             });
}

std::vector<std::string> PhotoLibrary::findPhotos(const std::string &folder, size_t limit)
{
    namespace fs = std::filesystem;
    std::vector<std::string> paths;
    std::error_code error;
    fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, error);
    const fs::recursive_directory_iterator end;
    while (!error && it != end && paths.size() < limit) {
        const fs::path &path = it->path();
        if (path.filename().string().starts_with('.')) {
            if (it->is_directory(error))
                it.disable_recursion_pending();
        } else if (it->is_regular_file(error) && isPhoto(path)) {
            paths.push_back(path.string());
        }
        it.increment(error);
    }
    std::sort(paths.begin(), paths.end());
    return paths;
}

ui::Image PhotoLibrary::shrunk(const ui::Image &image, int maxSide)
{
    const int longest = std::max(image.width(), image.height());
    if (image.isNull() || longest <= maxSide)
        return image;
    const double scale = double(maxSide) / longest;
    const int width = std::max(1, int(std::lround(image.width() * scale)));
    const int height = std::max(1, int(std::lround(image.height() * scale)));
    ui::Image result(width, height);
    for (int y = 0; y < height; ++y) {
        const int top = y * image.height() / height;
        const int bottom = std::max(top + 1, (y + 1) * image.height() / height);
        for (int x = 0; x < width; ++x) {
            const int left = x * image.width() / width;
            const int right = std::max(left + 1, (x + 1) * image.width() / width);
            uint64_t sum[4] = {};
            for (int sy = top; sy < bottom; ++sy) {
                const uint32_t *row = image.bits() + size_t(sy) * image.width();
                for (int sx = left; sx < right; ++sx) {
                    const uint32_t pixel = row[sx];
                    sum[0] += pixel >> 24;
                    sum[1] += (pixel >> 16) & 0xff;
                    sum[2] += (pixel >> 8) & 0xff;
                    sum[3] += pixel & 0xff;
                }
            }
            const uint64_t count = uint64_t(bottom - top) * uint64_t(right - left);
            result.bits()[size_t(y) * width + x] = uint32_t((sum[0] / count) << 24 | (sum[1] / count) << 16
                                                            | (sum[2] / count) << 8 | (sum[3] / count));
        }
    }
    return result;
}

} // namespace cutefish::shell
