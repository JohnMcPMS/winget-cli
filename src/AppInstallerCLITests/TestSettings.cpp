// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#include "pch.h"
#include "TestCommon.h"
#include "TestSettings.h"
#include "TestHooks.h"
#include <winget/Settings.h>

using namespace AppInstaller::Settings;

namespace TestCommon
{
    SourceIdentityTestEnvironment::PathOverrides::~PathOverrides()
    {
        AppInstaller::Repository::TestHook_ClearSourceFactoryOverrides();
        for (const auto& [path, details] : OriginalPaths)
        {
            AppInstaller::Runtime::TestHook_SetPathOverride(path, details);
        }
    }

    SourceIdentityTestEnvironment::SourceIdentityTestEnvironment()
    {
        using namespace AppInstaller::Runtime;
        AppInstaller::Repository::TestHook_ClearSourceFactoryOverrides();
        for (auto path : { PathName::LocalState, PathName::StandardSettings, PathName::SecureSettingsForRead, PathName::SecureSettingsForWrite })
        {
            Paths.OriginalPaths.emplace_back(path, GetPathDetailsFor(path));
        }
        TestHook_SetPathOverride(PathName::LocalState, Directory.GetPath() / "state");
        TestHook_SetPathOverride(PathName::StandardSettings, Directory.GetPath() / "settings");
        TestHook_SetPathOverride(PathName::SecureSettingsForRead, Directory.GetPath() / "secure");
        TestHook_SetPathOverride(PathName::SecureSettingsForWrite, Directory.GetPath() / "secure");
        SetSetting(Stream::UserSources, "Sources:\n");
    }

    namespace
    {
        void DeleteUserSettingsFilesInternal()
        {
            auto settingsPath = UserSettings::SettingsFilePath();
            if (std::filesystem::exists(settingsPath))
            {
                std::filesystem::remove(settingsPath);
            }

            auto settingsBackupPath = GetPathTo(Stream::BackupUserSettings);
            if (std::filesystem::exists(settingsBackupPath))
            {
                std::filesystem::remove(settingsBackupPath);
            }
        }
    }

    void SetSetting(const AppInstaller::Settings::StreamDefinition& stream, std::string_view value)
    {
        REQUIRE(Stream{ stream }.Set(value));
    }

    void RemoveSetting(const AppInstaller::Settings::StreamDefinition& stream)
    {
        Stream{ stream }.Remove();
    }

    std::filesystem::path GetPathTo(const AppInstaller::Settings::StreamDefinition& stream)
    {
        return Stream{ stream }.GetPath();
    }

    UserSettingsFileGuard::UserSettingsFileGuard()
    {
        DeleteUserSettingsFilesInternal();
    }

    UserSettingsFileGuard::~UserSettingsFileGuard()
    {
        DeleteUserSettingsFilesInternal();
    }

    [[nodiscard]] UserSettingsFileGuard DeleteUserSettingsFiles()
    {
        return {};
    }

    GroupPolicyTestOverride::GroupPolicyTestOverride(const AppInstaller::Registry::Key& key) : GroupPolicy(key)
    {
        GroupPolicy::OverrideInstance(this);
    }

    GroupPolicyTestOverride::~GroupPolicyTestOverride()
    {
        GroupPolicy::ResetInstance();
    }

    void GroupPolicyTestOverride::SetState(TogglePolicy::Policy policy, PolicyState state)
    {
        m_toggles[policy] = state;
    }
}
