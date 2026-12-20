// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_FOLDER_CHOOSER_H_
#define CUTEFISH_SHELL_WIDGETS_FOLDER_CHOOSER_H_

#include <functional>
#include <optional>
#include <string>

#include "base/dbus.h"

namespace cutefish::shell {

// Asks the user for a folder.
class FolderChooser
{
public:
    // The folder, or nothing when the user cancelled or no dialog came up.
    using Done = std::function<void(std::optional<std::string> folder)>;

    virtual ~FolderChooser() = default;

    // A request still open is dropped for the new one.
    virtual void choose(const std::string &title, const std::string &startFolder, Done done) = 0;
};

// The file manager's chooser dialog, the one the desktop portal shows.
class FileManagerFolderChooser final : public FolderChooser
{
public:
    explicit FileManagerFolderChooser(base::dbus::Connection *bus);
    ~FileManagerFolderChooser() override;

    void choose(const std::string &title, const std::string &startFolder, Done done) override;

    // The org.cutefish.FileChooser request for one folder.
    static std::string request(const std::string &title, const std::string &startFolder);
    // The folder in its reply, or nothing.
    static std::optional<std::string> folderOf(const std::string &reply);

private:
    void close();

    base::dbus::Connection *m_bus;
    base::dbus::PendingCall m_pending;
    std::string m_id;
    int m_requests = 0;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_FOLDER_CHOOSER_H_
