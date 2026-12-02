// Copyright 2026 Claude <noreply@anthropic.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "render/gl_program_cache.h"

#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <utility>

#include "base/file.h"
#include "base/hash.h"
#include "base/paths.h"
#include "core/logging.h"
#include "render/gl_program.h"

namespace cutefish::render {

namespace {

// Bumped whenever the file layout or the link-time state that a binary keeps
// (such as the attribute locations) changes.
constexpr char kMagic[8] = {'C', 'F', 'G', 'L', 'P', 'R', 'G', '1'};
constexpr size_t kHeaderSize = sizeof(kMagic) + sizeof(uint32_t);
constexpr size_t kMaxBinarySize = size_t(64) * 1024 * 1024;

std::string glString(GLenum name)
{
    const auto *value = glGetString(name);
    return value ? reinterpret_cast<const char *>(value) : "";
}

} // namespace

GlProgramCache::GlProgramCache(std::string directory)
    : m_directory(directory.empty() ? base::paths::cacheHome() + "/cutefish/gl-programs"
                                    : std::move(directory))
{
}

bool GlProgramCache::available()
{
    // glGetProgramBinary is core from OpenGL ES 3.0; an ES 2 context would
    // need GL_OES_get_program_binary instead.
    int major = 0;
    int minor = 0;
    if (std::sscanf(glString(GL_VERSION).c_str(), "OpenGL ES %d.%d", &major, &minor) != 2
        || major < 3)
        return false;
    GLint formats = 0;
    glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
    return formats > 0;
}

std::string GlProgramCache::path(std::string_view vertex, std::string_view fragment) const
{
    base::CryptographicHash hash(base::CryptographicHash::Algorithm::Sha256);
    const auto add = [&hash](std::string_view part) {
        hash.addData(part);
        hash.addData(std::string_view("\0", 1));
    };
    add(std::string_view(kMagic, sizeof(kMagic)));
    add(glString(GL_VENDOR));
    add(glString(GL_RENDERER));
    add(glString(GL_VERSION));
    add(std::to_string(GlProgram::kPositionAttribute) + ":aPosition "
        + std::to_string(GlProgram::kTexCoordAttribute) + ":aTexCoord");
    add(vertex);
    add(fragment);
    std::string hex;
    for (const unsigned char byte : hash.result()) {
        char digits[3];
        std::snprintf(digits, sizeof(digits), "%02x", byte);
        hex += digits;
    }
    return m_directory + '/' + hex + ".bin";
}

GLuint GlProgramCache::load(std::string_view vertex, std::string_view fragment) const
{
    const std::string file = path(vertex, fragment);
    const std::optional<std::string> contents = base::file::read(file);
    if (!contents)
        return 0;
    const auto discard = [&file](const char *reason) {
        CF_DEBUG(cfRender) << "Discarding cached program" << file << reason;
        ::unlink(file.c_str());
        return GLuint(0);
    };
    if (contents->size() <= kHeaderSize || contents->size() > kHeaderSize + kMaxBinarySize
        || std::memcmp(contents->data(), kMagic, sizeof(kMagic)) != 0)
        return discard("(not a program binary)");

    uint32_t format = 0;
    std::memcpy(&format, contents->data() + sizeof(kMagic), sizeof(format));
    const GLuint program = glCreateProgram();
    if (!program)
        return 0;
    glProgramBinary(program, format, contents->data() + kHeaderSize,
                    GLsizei(contents->size() - kHeaderSize));
    GLint status = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &status);
    if (status != GL_TRUE) {
        glDeleteProgram(program);
        // A driver may turn down its own binary, e.g. after an update that
        // kept the version string.
        return discard("(rejected by the driver)");
    }
    return program;
}

bool GlProgramCache::store(GLuint program, std::string_view vertex, std::string_view fragment) const
{
    GLint length = 0;
    glGetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &length);
    if (length <= 0 || size_t(length) > kMaxBinarySize)
        return false;
    std::string contents(kHeaderSize + size_t(length), '\0');
    GLenum format = 0;
    GLsizei written = 0;
    glGetProgramBinary(program, length, &written, &format, contents.data() + kHeaderSize);
    if (written <= 0)
        return false;
    contents.resize(kHeaderSize + size_t(written));
    std::memcpy(contents.data(), kMagic, sizeof(kMagic));
    const auto format32 = uint32_t(format);
    std::memcpy(contents.data() + sizeof(kMagic), &format32, sizeof(format32));
    const std::string file = path(vertex, fragment);
    if (!base::file::writeAtomically(file, contents)) {
        CF_DEBUG(cfRender) << "Could not save a program binary to" << file;
        return false;
    }
    return true;
}

} // namespace cutefish::render
