// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_PHOTO_LIBRARY_H_
#define CUTEFISH_SHELL_WIDGETS_PHOTO_LIBRARY_H_

#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "base/signal.h"
#include "base/thread_pool.h"
#include "ui/image.h"

namespace cutefish::shell {

// The pictures of a folder, one at a time in a shuffled order, read and
// shrunk off the loop for the Photos widget.
class PhotoLibrary
{
public:
    // At most this many pictures are listed.
    static constexpr size_t kMaxPhotos = 5000;
    // The longest side a picture is kept at: a large widget at 2x.
    static constexpr int kMaxSide = 688;

    explicit PhotoLibrary(std::string folder, uint32_t seed = std::random_device {}());

    const std::string &folder() const { return m_folder; }
    // Read at once when active, its first picture replacing the one shown.
    void setFolder(std::string folder);

    // Inactive, it reads nothing and lets its picture go.
    void setActive(bool active);
    bool isActive() const { return m_active; }
    // The next picture; past the last one the folder is read again.
    void next();

    // Whether the folder has been read since the library became active.
    bool isScanned() const { return m_scanned; }
    bool isEmpty() const { return m_paths.empty(); }
    // The picture shown and its file; null and empty before one is read.
    const ui::Image &image() const { return m_image; }
    const std::string &path() const { return m_shownPath; }

    // The picture, or the folder's list, changed.
    base::Signal<> changed;

    // The pictures under a folder and its subfolders, hidden ones left out,
    // sorted by path.
    static std::vector<std::string> findPhotos(const std::string &folder, size_t limit = kMaxPhotos);
    // Shrunk by averaging so its longest side is at most `maxSide`; a
    // picture already that small comes back as it is.
    static ui::Image shrunk(const ui::Image &image, int maxSide);

private:
    void scan();
    void load();

    std::string m_folder;
    std::mt19937 m_random;
    bool m_active = false;
    bool m_scanned = false;
    std::vector<std::string> m_paths;
    size_t m_index = 0;
    ui::Image m_image;
    std::string m_shownPath;
    // Pictures that could not be read, tried in a row, before giving up.
    size_t m_failures = 0;
    base::Job m_scan;
    base::Job m_load;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_PHOTO_LIBRARY_H_
