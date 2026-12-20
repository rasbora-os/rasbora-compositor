// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/folder_chooser.h"

#include <climits>
#include <utility>

#include "base/json.h"
#include "base/logging.h"
#include "base/url.h"

namespace cutefish::shell {

static const base::LogCategory cfFolderChooser("cutefish.shell.widgets");

static constexpr const char *kService = "org.cutefish.FileChooser";
static constexpr const char *kPath = "/org/cutefish/FileChooser";

FileManagerFolderChooser::FileManagerFolderChooser(base::dbus::Connection *bus)
    : m_bus(bus)
{
}

FileManagerFolderChooser::~FileManagerFolderChooser()
{
    close();
}

void FileManagerFolderChooser::choose(const std::string &title, const std::string &startFolder, Done done)
{
    close();
    if (!m_bus) {
        done(std::nullopt);
        return;
    }
    m_id = "/org/cutefish/Widgets/FolderChooser/" + std::to_string(++m_requests);
    base::dbus::Message open = m_bus->newMethodCall(kService, kPath, kService, "Open");
    open.append(m_id, request(title, startFolder));
    // The dialog stays open as long as the user leaves it.
    m_pending = m_bus->callAsync(
            open,
            [this, done = std::move(done)](const base::dbus::Reply &reply) {
                m_id.clear();
                const std::optional<std::string> result = reply.value<std::string>();
                if (!result) {
                    CF_WARNING(cfFolderChooser) << "The folder chooser failed:" << reply.error().message;
                    done(std::nullopt);
                    return;
                }
                done(folderOf(*result));
            },
            std::chrono::milliseconds(INT_MAX));
}

void FileManagerFolderChooser::close()
{
    if (m_id.empty())
        return;
    m_pending = {};
    base::dbus::Message close = m_bus->newMethodCall(kService, kPath, kService, "Close");
    close.append(m_id);
    m_bus->send(close);
    m_id.clear();
}

std::string FileManagerFolderChooser::request(const std::string &title, const std::string &startFolder)
{
    base::json::Value request = base::json::Value::object();
    request.insert("mode", "OpenFile");
    request.insert("directory", true);
    request.insert("multiple", false);
    request.insert("title", title);
    request.insert("current_folder", startFolder);
    return request.serialize();
}

std::optional<std::string> FileManagerFolderChooser::folderOf(const std::string &reply)
{
    const std::optional<base::json::Value> result = base::json::Value::parse(reply);
    if (!result || !result->isObject() || (*result)["response"].toInt(1) != 0)
        return std::nullopt;
    const base::json::Value &uris = (*result)["uris"];
    if (!uris.isArray() || uris.size() == 0)
        return std::nullopt;
    return base::url::toLocalFile(uris[0].toString());
}

} // namespace cutefish::shell
