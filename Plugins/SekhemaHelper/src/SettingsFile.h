#pragma once
// SettingsFile.h — config/settings.json on disk: read once, written whole (a temporary file
// that replaces the old one) and only when something changed. A damaged or unreadable file is
// never overwritten by defaults: nothing is written until the user changes a setting, and a
// copy of it is kept.
#include "Settings.h"
#include <filesystem>
#include <string>

namespace sekhema {

class SettingsFile {
public:
    enum class Result {
        Missing,      // no file yet: the settings stay as they are
        Loaded,
        Corrupt,      // no JSON object: copied to settings.json.corrupt before it is replaced
        Unreadable,   // there, but it cannot be opened now: read again at the next Save
    };

    Result Load(Settings& settings, const std::filesystem::path& pluginDir);

    // The host's autosave calls this every minute. Reads an unreadable file again first
    // (`settings` then take its values). False when a needed write failed.
    bool Save(Settings& settings, const std::filesystem::path& pluginDir);

private:
    std::string m_text;        // the file's content as last read or written, "" = not known
    std::string m_untouched;   // the user's settings when the writes were held, "" = not held
    bool m_unreadable = false;
    bool m_copyMissing = false;   // the file on disk has no copy yet: not to be replaced
};

} // namespace sekhema
