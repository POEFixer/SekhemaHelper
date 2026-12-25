#include "SettingsFile.h"

#include "../../../POEFixer/core/FileIO.h"

#include <Windows.h>
#include <fstream>
#include <iterator>
#include <system_error>

namespace sekhema {

static std::filesystem::path PathIn(const std::filesystem::path& pluginDir) {
    return pluginDir / "config" / "settings.json";
}

// Only "not found" counts as absent: a file another program holds is still there.
static bool Present(const std::filesystem::path& path) {
    if (::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    const DWORD error = ::GetLastError();
    return error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND;
}

static bool CopyBeside(const std::filesystem::path& path, const wchar_t* suffix) {
    std::filesystem::path copy = path;
    copy += suffix;
    return ::CopyFileW(path.c_str(), copy.c_str(), FALSE) != 0;
}

// What the user set: the dashboard also opens by itself at a trial's start.
static std::string UserText(Settings settings) {
    settings.dashboardVisible = true;
    return settings.ToJson();
}

SettingsFile::Result SettingsFile::Load(Settings& settings, const std::filesystem::path& pluginDir) {
    const std::filesystem::path path = PathIn(pluginDir);
    m_text.clear();
    m_untouched.clear();
    m_unreadable = false;
    m_copyMissing = false;

    Result result = Result::Missing;
    if (Present(path)) {
        std::ifstream in(path, std::ios::binary);
        std::string text;
        if (in.is_open()) text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        if (!in.is_open() || in.bad()) {
            result = Result::Unreadable;
        } else if (settings.FromJson(text)) {
            result = Result::Loaded;
            m_text = std::move(text);
        } else {
            in.close();
            m_copyMissing = !CopyBeside(path, L".corrupt");
            result = Result::Corrupt;
        }
    }
    settings.MergeDefaults();
    if (result == Result::Corrupt || result == Result::Unreadable) m_untouched = UserText(settings);
    if (result == Result::Unreadable) m_unreadable = m_copyMissing = true;
    return result;
}

bool SettingsFile::Save(Settings& settings, const std::filesystem::path& pluginDir) {
    const std::filesystem::path path = PathIn(pluginDir);
    if (!m_untouched.empty()) {
        const bool edited = UserText(settings) != m_untouched;
        if (!edited && !m_unreadable) return true;
        if (!edited) {
            const Result again = Load(settings, pluginDir);
            if (again != Result::Missing) return true;
        }
        // Edited over a file that has no copy (unreadable, or its copy failed): it is copied
        // first, and while that is not possible the edit waits for the next save.
        if (m_copyMissing && Present(path) && !CopyBeside(path, m_unreadable ? L".unreadable" : L".corrupt"))
            return false;
        m_untouched.clear();
        m_unreadable = false;
        m_copyMissing = false;
    }

    std::string text = settings.ToJson();
    if (text == m_text && Present(path)) return true;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (!FileIO::AtomicWrite(path, text)) {
        m_text.clear();
        return false;
    }
    m_text = std::move(text);
    return true;
}

} // namespace sekhema
