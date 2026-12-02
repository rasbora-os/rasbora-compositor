// Copyright 2026 Claude <noreply@anthropic.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <GLES3/gl3.h>
#include <gtest/gtest.h>
#include <filesystem>
#include <memory>
#include <string>

#include "render/egl_context.h"
#include "render/gl_program.h"
#include "render/gl_program_cache.h"
#include "base/file.h"
#include "temporary_directory.h"

using namespace cutefish;
using namespace cutefish::render;
using cutefish::test::TemporaryDirectory;

namespace {

constexpr char vertex[] =
        "attribute vec2 aPosition; void main() { gl_Position = vec4(aPosition, 0., 1.); }";
constexpr char fragment[] = "precision mediump float; void main() { gl_FragColor = vec4(1.); }";
constexpr char otherFragment[] =
        "precision mediump float; void main() { gl_FragColor = vec4(0., 1., 0., 1.); }";
constexpr char invalid[] = "this is not GLSL";

size_t fileCount(const std::string &directory)
{
    std::error_code error;
    size_t count = 0;
    for (auto it = std::filesystem::directory_iterator(directory, error);
         !error && it != std::filesystem::directory_iterator(); it.increment(error))
        ++count;
    return count;
}

GLint linkStatus(GLuint program)
{
    GLint status = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &status);
    return status;
}

class GlProgramCacheTest : public testing::Test
{
protected:
    void SetUp() override
    {
        m_context = EglContext::createSurfaceless();
        ASSERT_TRUE(m_context);
        if (!GlProgramCache::available())
            GTEST_SKIP() << "This driver cannot save program binaries";
        m_cache = std::make_unique<GlProgramCache>(m_directory.path());
    }

    std::shared_ptr<EglContext> m_context;
    TemporaryDirectory m_directory;
    std::unique_ptr<GlProgramCache> m_cache;
};

} // namespace

TEST_F(GlProgramCacheTest, LinkedProgramIsSavedAndLoaded)
{
    EXPECT_EQ(m_cache->load(vertex, fragment), 0u);

    auto program = GlProgram::create(vertex, fragment, m_cache.get());
    ASSERT_TRUE(program);
    EXPECT_TRUE(std::filesystem::exists(m_cache->path(vertex, fragment)));
    EXPECT_EQ(fileCount(m_directory.path()), 1u);

    const GLuint loaded = m_cache->load(vertex, fragment);
    ASSERT_NE(loaded, 0u);
    EXPECT_EQ(linkStatus(loaded), GL_TRUE);
    EXPECT_EQ(glGetAttribLocation(loaded, "aPosition"), GLint(GlProgram::kPositionAttribute));
    glDeleteProgram(loaded);

    auto again = GlProgram::create(vertex, fragment, m_cache.get());
    ASSERT_TRUE(again);
    EXPECT_EQ(again.attribute("aPosition"), GLint(GlProgram::kPositionAttribute));
    EXPECT_EQ(fileCount(m_directory.path()), 1u);
}

TEST_F(GlProgramCacheTest, EachSourceHasItsOwnEntry)
{
    EXPECT_NE(m_cache->path(vertex, fragment), m_cache->path(vertex, otherFragment));
    EXPECT_EQ(m_cache->path(vertex, fragment), m_cache->path(vertex, fragment));
    EXPECT_EQ(std::filesystem::path(m_cache->path(vertex, fragment)).parent_path(),
              std::filesystem::path(m_directory.path()));

    ASSERT_TRUE(GlProgram::create(vertex, fragment, m_cache.get()));
    ASSERT_TRUE(GlProgram::create(vertex, otherFragment, m_cache.get()));
    EXPECT_EQ(fileCount(m_directory.path()), 2u);
}

TEST_F(GlProgramCacheTest, DamagedEntryIsDiscardedAndRebuilt)
{
    const std::string file = m_cache->path(vertex, fragment);
    ASSERT_TRUE(base::file::writeAtomically(file, "CFGLPRG1\x01\x02\x03\x04 not a binary"));
    EXPECT_EQ(m_cache->load(vertex, fragment), 0u);
    EXPECT_FALSE(std::filesystem::exists(file));

    ASSERT_TRUE(base::file::writeAtomically(file, "short"));
    EXPECT_EQ(m_cache->load(vertex, fragment), 0u);
    EXPECT_FALSE(std::filesystem::exists(file));

    ASSERT_TRUE(base::file::writeAtomically(file, "garbage"));
    auto program = GlProgram::create(vertex, fragment, m_cache.get());
    ASSERT_TRUE(program);
    EXPECT_EQ(linkStatus(program), GL_TRUE);
    const GLuint loaded = m_cache->load(vertex, fragment);
    EXPECT_NE(loaded, 0u);
    glDeleteProgram(loaded);
}

TEST_F(GlProgramCacheTest, FailedProgramIsNotSaved)
{
    EXPECT_FALSE(GlProgram::create(invalid, fragment, m_cache.get()));
    EXPECT_FALSE(GlProgram::create(vertex, invalid, m_cache.get()));
    EXPECT_EQ(fileCount(m_directory.path()), 0u);
}

TEST_F(GlProgramCacheTest, UnwritableDirectoryStillLinks)
{
    const std::string blocker = m_directory.filePath("file");
    ASSERT_TRUE(m_directory.write("file", "not a directory"));
    GlProgramCache cache(blocker + "/programs");
    auto program = GlProgram::create(vertex, fragment, &cache);
    ASSERT_TRUE(program);
    EXPECT_EQ(linkStatus(program), GL_TRUE);
    EXPECT_EQ(cache.load(vertex, fragment), 0u);
}

TEST(GlProgramCacheDefault, UsesTheUserCache)
{
    GlProgramCache cache;
    EXPECT_FALSE(cache.directory().empty());
    EXPECT_NE(cache.directory().find("/cutefish/gl-programs"), std::string::npos);
}
