/***************************************************************************
 telemetry.cpp
 -------------------
 copyright            : (C) 2026 Terranum
 ***************************************************************************/

#include "telemetry.h"

#include <sentry.h>
#include <wx/config.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>

#include "version.h"

namespace Telemetry {

const wxString CONFIG_SECTION = "TELEMETRY";
const wxString CONFIG_SEND_USAGE = "SEND_USAGE_STATISTICS";
const wxString CONFIG_SEND_CRASH = "SEND_CRASH_REPORTS";
const wxString CONFIG_INSTALL_ID = "INSTALLATION_ID";

namespace {

const char* const SENTRY_DSN =
    "https://6bec436bbd2d8d905fcad2e01b99ed4d@o4512641479475200.ingest.de.sentry.io/4512641487470672";

bool s_running = false;           // sentry_init() succeeded
bool s_crash_backend = false;     // started with the crashpad backend

struct Settings {
    bool send_usage = true;
    bool send_crash = true;
};

Settings _read_settings() {
    Settings settings;
    wxConfigBase* config = wxConfigBase::Get(false);
    if (config == nullptr) {
        return settings;
    }
    settings.send_usage = config->ReadBool(CONFIG_SECTION + "/" + CONFIG_SEND_USAGE, true);
    settings.send_crash = config->ReadBool(CONFIG_SECTION + "/" + CONFIG_SEND_CRASH, true);
    return settings;
}

wxString _release_name() {
    wxString release(SOFTWARE_NAME);
    release << "@" << ToolMap_MAJOR_VERSION << "." << ToolMap_MINOR_VERSION << "." << GIT_NUMBER;
    return release;
}

/// Starts Sentry. Without crash reports the crash backend (crashpad) is not installed at all: only the session
/// started explicitly by Start() (usage statistics) can leave the computer.
bool _init(bool with_crash_backend) {
    wxFileName database(wxStandardPaths::Get().GetUserDataDir(), wxEmptyString);
    database.AppendDir(".sentry-native");
    if (!database.DirExists() && !database.Mkdir(wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) {
        wxLogWarning(_("Unable to create the folder '%s', crash reports are disabled."), database.GetPath());
        return false;
    }

    sentry_options_t* options = sentry_options_new();
    sentry_options_set_dsn(options, SENTRY_DSN);
#ifdef __WXMSW__
    sentry_options_set_database_pathw(options, database.GetPath().wc_str());
#else
    sentry_options_set_database_path(options, database.GetPath().utf8_str());
#endif
    sentry_options_set_release(options, _release_name().utf8_str());

    // Define the platform
#if defined (__WXMSW__)
    const wxString platform = "windows";
#elif defined (__WXOSX__)
    const wxString platform = "macos";
#else
    const wxString platform = "linux";
#endif

#ifdef NDEBUG
    const wxString environment = "production-" + platform;
#else
    const wxString environment = "development-" + platform;
    sentry_options_set_debug(options, 1);
#endif
    sentry_options_set_environment(options, environment.utf8_str());
    // Uploads (crashpad included) only happen while consent is given: it lets ApplySettings() stop crash reports
    // immediately, crashpad can't be uninstalled by sentry_close() on macOS.
    sentry_options_set_require_user_consent(options, 1);
    if (!with_crash_backend) {
        sentry_options_set_backend(options, nullptr);
    }
    // The session (Release Health: starts and active installations) is started by Start() once the user is set and
    // only with usage statistics: the automatic one would start before the user and even without usage statistics.
    sentry_options_set_auto_session_tracking(options, 0);
    if (sentry_init(options) != 0) {  // sentry_init takes ownership of options
        wxLogWarning(_("Unable to initialise the crash reporting."));
        return false;
    }
    s_running = true;
    s_crash_backend = with_crash_backend;
    return true;
}

void _set_user(bool send_usage) {
    const wxString id = send_usage ? GetInstallationId() : wxString();
    if (id.IsEmpty()) {
        sentry_remove_user();
        return;
    }
    sentry_value_t user = sentry_value_new_object();
    sentry_value_set_by_key(user, "id", sentry_value_new_string(id.utf8_str()));
    sentry_set_user(user);
}

}  // namespace

wxString GetInstallationId() {
    wxConfigBase* config = wxConfigBase::Get(false);
    if (config == nullptr) {
        return wxEmptyString;
    }
    const wxString key = CONFIG_SECTION + "/" + CONFIG_INSTALL_ID;
    wxString id = config->Read(key, wxEmptyString);
    if (id.IsEmpty()) {
        sentry_uuid_t uuid = sentry_uuid_new_v4();
        char buffer[37];
        sentry_uuid_as_string(&uuid, buffer);
        id = wxString::FromUTF8(buffer);
        config->Write(key, id);
        config->Flush();
    }
    return id;
}

void Start() {
    const Settings settings = _read_settings();
    if (!settings.send_usage && !settings.send_crash) {
        return;
    }
    if (!_init(settings.send_crash)) {
        return;
    }
    _set_user(settings.send_usage);
    sentry_user_consent_give();
    if (settings.send_usage) {
        // one session per application start, the installation id (user) counts the active installations
        sentry_start_session();
    }
}

void ApplySettings() {
    const Settings settings = _read_settings();
    if (!s_running) {
        // Sentry was off: start it for crash reports only, no session (this start was not counted).
        if (settings.send_crash && _init(true)) {
            _set_user(settings.send_usage);
            sentry_user_consent_give();
        }
        return;
    }
    if (!settings.send_usage) {
        // before removing the user: the session must end with the id it started with
        sentry_end_session();
    }
    _set_user(settings.send_usage);
    if (settings.send_crash && !s_crash_backend) {
        // started for usage statistics only: restart with the crash backend, without a new session (this start
        // would be counted twice)
        sentry_close();
        s_running = false;
        if (_init(true)) {
            _set_user(settings.send_usage);
            sentry_user_consent_give();
        }
        return;
    }
    if (settings.send_crash) {
        sentry_user_consent_give();
    } else {
        // nothing is uploaded anymore, crash reports of this session included
        sentry_user_consent_revoke();
    }
}

void Stop() {
    if (s_running) {
        sentry_close();
        s_running = false;
    }
}

}  // namespace Telemetry
