// Copyright 2026 Claude <noreply@anthropic.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <GLES3/gl3.h>
#include <string>
#include <string_view>

namespace cutefish::render {

// Linked programs saved as driver binaries, so a start does not wait for the
// shader compiler. Every call needs a current context: the binaries are only
// good for the driver that wrote them.
class GlProgramCache
{
public:
    // Empty `directory` is the user's cache.
    explicit GlProgramCache(std::string directory = {});

    const std::string &directory() const { return m_directory; }

    // Whether the current context can save and load program binaries.
    static bool available();

    // A program linked from these sources before on this driver, or 0.
    GLuint load(std::string_view vertex, std::string_view fragment) const;

    // Saves a program linked with GL_PROGRAM_BINARY_RETRIEVABLE_HINT.
    bool store(GLuint program, std::string_view vertex, std::string_view fragment) const;

    // The file that holds these sources' binary for the current driver.
    std::string path(std::string_view vertex, std::string_view fragment) const;

private:
    std::string m_directory;
};

} // namespace cutefish::render
