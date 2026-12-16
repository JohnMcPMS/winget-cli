// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#include "pch.h"
#include "TestCommon.h"
#include "TestHooks.h"
#include "TestSettings.h"
#include "TestSource.h"
#include <AppInstallerErrors.h>
#include <AppInstallerFileLogger.h>
#include <AppInstallerRuntime.h>
#include <AppInstallerSynchronization.h>
#include <Microsoft/SQLiteIndexSource.h>
#include <PackageTrackingCatalogSourceFactory.h>
#include <SourceList.h>
#include <winget/ManifestYamlParser.h>
#include <winget/PackageTrackingCatalog.h>
#include <winget/SQLiteMetadataTable.h>
#include <winget/ThreadGlobals.h>

using namespace std::string_literals;
using namespace TestCommon;
using namespace AppInstaller::Manifest;
using namespace AppInstaller::Repository;
using namespace AppInstaller::Repository::Microsoft;
using namespace AppInstaller::SQLite;
using namespace AppInstaller::Utility;

namespace
{
    static Source SimpleTestSetup(const std::string& filePath, SourceDetails& details, Manifest& manifest, std::string& relativePath)
    {
        SQLiteIndex index = SQLiteIndex::CreateNew(filePath, AppInstaller::SQLite::Version::Latest(), SQLiteIndex::CreateOptions::SupportPathless | SQLiteIndex::CreateOptions::DisableDependenciesSupport);

        TestDataFile testManifest("Manifest-Good.yaml");
        manifest = YamlParser::CreateFromPath(testManifest);

        relativePath = testManifest.GetPath().filename().u8string();

        index.AddManifest(manifest, relativePath);

        details.Identifier = "*SimpleTestSetup";
        details.Name = "TestName";
        details.Type = "TestType";
        details.Arg = testManifest.GetPath().parent_path().u8string();
        details.Data = "";

        auto result = std::make_shared<SQLiteIndexSource>(details, std::move(index));

        PackageTrackingCatalog::RemoveForSource(result->GetIdentifier());

        return { result };
    }

    struct TestCatalog : public PackageTrackingCatalog
    {
        using PackageTrackingCatalog::CreateForSource;
    };

    PackageTrackingCatalog CreatePackageTrackingCatalogForSource(const Source& source)
    {
        return TestCatalog::CreateForSource(source);
    }

    struct TrackingIdentityTest
    {
        GroupPolicyTestOverride Policies;
        TempDirectory Directory{ "tracking_identity" };
        struct PathOverrides
        {
            std::vector<std::pair<AppInstaller::Runtime::PathName, AppInstaller::Filesystem::PathDetails>> OriginalPaths;

            ~PathOverrides()
            {
                for (const auto& [path, details] : OriginalPaths)
                {
                    AppInstaller::Runtime::TestHook_SetPathOverride(path, details);
                }
            }
        } Paths;

        TrackingIdentityTest()
        {
            using namespace AppInstaller::Runtime;
            for (auto path : { PathName::LocalState, PathName::StandardSettings, PathName::SecureSettingsForRead, PathName::SecureSettingsForWrite })
            {
                Paths.OriginalPaths.emplace_back(path, GetPathDetailsFor(path));
            }
            TestHook_SetPathOverride(PathName::LocalState, Directory.GetPath() / "state");
            TestHook_SetPathOverride(PathName::StandardSettings, Directory.GetPath() / "settings");
            TestHook_SetPathOverride(PathName::SecureSettingsForRead, Directory.GetPath() / "secure");
            TestHook_SetPathOverride(PathName::SecureSettingsForWrite, Directory.GetPath() / "secure");
            SetSetting(AppInstaller::Settings::Stream::UserSources, "Sources:\n");
        }

        Source CreateSource(std::string_view identifier)
        {
            auto source = std::make_shared<TestSource>();
            source->Details.Identifier = identifier;
            source->Details.Origin = SourceOrigin::User;
            return Source{ source };
        }

        std::filesystem::path CreateLegacyCatalog(std::string_view identifier)
        {
            auto path = AppInstaller::Runtime::GetPathTo(AppInstaller::Runtime::PathName::LocalState) /
                MakeSuitablePathPart(identifier) / "installed.db";
            std::filesystem::create_directories(path.parent_path());
            auto index = SQLiteIndex::CreateNew(path.u8string(), AppInstaller::SQLite::Version::Latest(),
                SQLiteIndex::CreateOptions::SupportPathless | SQLiteIndex::CreateOptions::DisableDependenciesSupport);
            auto manifest = YamlParser::CreateFromPath(TestDataFile{ "Manifest-Good.yaml" });
            auto id = index.AddManifest(manifest);
            index.SetMetadataByManifestId(id, PackageVersionMetadata::InstalledType, "exe");
            return path;
        }

        void SetConfiguredIdentifiers(std::string_view first, std::string_view second)
        {
            std::ostringstream settings;
            settings << "Sources:\n";
            int i = 0;
            for (auto identifier : { first, second })
            {
                settings << "  - Name: TrackingIdentity" << ++i << "\n"
                    "    Type: Microsoft.Rest\n"
                    "    Arg: https://tracking-identity.test\n"
                    "    Data: \"\"\n"
                    "    Identifier: \"" << identifier << "\"\n"
                    "    IsTombstone: false\n";
            }
            SetSetting(AppInstaller::Settings::Stream::UserSources, settings.str());
        }
    };

    struct TrackingLockProgress : TestProgress
    {
        wil::unique_event Waiting;
        std::atomic<bool> Cancelled = false;
        size_t Checks = 0;

        TrackingLockProgress()
        {
            Waiting.create();
        }

        bool IsCancelledBy(AppInstaller::CancelReason) override
        {
            if (++Checks >= 2)
            {
                Waiting.SetEvent();
            }
            return Cancelled;
        }
    };
}

TEST_CASE("TrackingCatalog_Create", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    TempFile tempFile{ "repolibtest_tempdb"s, ".db"s };
    INFO("Using temporary file named: " << tempFile.GetPath());

    SourceDetails details;
    Manifest manifest;
    std::string relativePath;
    auto source = SimpleTestSetup(tempFile, details, manifest, relativePath);

    PackageTrackingCatalog catalog = CreatePackageTrackingCatalogForSource(source);
}

TEST_CASE("TrackingCatalog_Install", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    TempFile tempFile{ "repolibtest_tempdb"s, ".db"s };
    INFO("Using temporary file named: " << tempFile.GetPath());

    SourceDetails details;
    Manifest manifest;
    std::string relativePath;
    auto source = SimpleTestSetup(tempFile, details, manifest, relativePath);

    PackageTrackingCatalog catalog = CreatePackageTrackingCatalogForSource(source);

    SearchRequest request;
    request.Filters.emplace_back(PackageMatchField::Id, MatchType::Exact, manifest.Id);

    SearchResult resultBefore = catalog.Search(request);
    REQUIRE(resultBefore.Matches.size() == 0);

    catalog.RecordInstall(manifest, manifest.Installers[0], false);

    SearchResult resultAfter = catalog.Search(request);
    REQUIRE(resultAfter.Matches.size() == 1);
    REQUIRE(resultAfter.Matches[0].Package->GetAvailable().size() == 1);

    auto trackingVersion = resultAfter.Matches[0].Package->GetAvailable()[0]->GetLatestVersion();
    REQUIRE(trackingVersion);

    auto metadata = trackingVersion->GetMetadata();
    REQUIRE(metadata.find(PackageVersionMetadata::TrackingWriteTime) != metadata.end());
}

TEST_CASE("TrackingCatalog_Reinstall", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    TempFile tempFile{ "repolibtest_tempdb"s, ".db"s };
    INFO("Using temporary file named: " << tempFile.GetPath());

    SourceDetails details;
    Manifest manifest;
    std::string relativePath;
    auto source = SimpleTestSetup(tempFile, details, manifest, relativePath);

    PackageTrackingCatalog catalog = CreatePackageTrackingCatalogForSource(source);

    SearchRequest request;
    request.Filters.emplace_back(PackageMatchField::Id, MatchType::Exact, manifest.Id);

    catalog.RecordInstall(manifest, manifest.Installers[0], false);

    SearchResult resultBefore = catalog.Search(request);
    REQUIRE(resultBefore.Matches.size() == 1);
    REQUIRE(resultBefore.Matches[0].Package->GetAvailable().size() == 1);
    REQUIRE(resultBefore.Matches[0].Package->GetAvailable()[0]->GetLatestVersion()->GetProperty(PackageVersionProperty::Name) ==
        manifest.DefaultLocalization.Get<Localization::PackageName>());

    // Change name
    std::string newName = "New Package Name";
    manifest.DefaultLocalization.Add<Localization::PackageName>(newName);

    catalog.RecordInstall(manifest, manifest.Installers[0], false);

    SearchResult resultAfter = catalog.Search(request);
    REQUIRE(resultAfter.Matches.size() == 1);
    REQUIRE(resultAfter.Matches[0].Package->GetAvailable().size() == 1);
    REQUIRE(resultAfter.Matches[0].Package->GetAvailable()[0]->GetLatestVersion()->GetProperty(PackageVersionProperty::Name) ==
        newName);
}

TEST_CASE("TrackingCatalog_Upgrade", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    TempFile tempFile{ "repolibtest_tempdb"s, ".db"s };
    INFO("Using temporary file named: " << tempFile.GetPath());

    SourceDetails details;
    Manifest manifest;
    std::string relativePath;
    auto source = SimpleTestSetup(tempFile, details, manifest, relativePath);

    PackageTrackingCatalog catalog = CreatePackageTrackingCatalogForSource(source);

    SearchRequest request;
    request.Filters.emplace_back(PackageMatchField::Id, MatchType::Exact, manifest.Id);

    catalog.RecordInstall(manifest, manifest.Installers[0], false);

    SearchResult resultBefore = catalog.Search(request);
    REQUIRE(resultBefore.Matches.size() == 1);
    REQUIRE(resultBefore.Matches[0].Package->GetAvailable().size() == 1);
    REQUIRE(resultBefore.Matches[0].Package->GetAvailable()[0]->GetLatestVersion()->GetProperty(PackageVersionProperty::Version) ==
        manifest.Version);

    // Change version
    manifest.Version = "99.1.2.3";

    catalog.RecordInstall(manifest, manifest.Installers[0], true);

    SearchResult resultAfter = catalog.Search(request);
    REQUIRE(resultAfter.Matches.size() == 1);
    REQUIRE(resultAfter.Matches[0].Package->GetAvailable().size() == 1);
    REQUIRE(resultAfter.Matches[0].Package->GetAvailable()[0]->GetLatestVersion()->GetProperty(PackageVersionProperty::Version) ==
        manifest.Version);
}

TEST_CASE("TrackingCatalog_Uninstall", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    TempFile tempFile{ "repolibtest_tempdb"s, ".db"s };
    INFO("Using temporary file named: " << tempFile.GetPath());

    SourceDetails details;
    Manifest manifest;
    std::string relativePath;
    auto source = SimpleTestSetup(tempFile, details, manifest, relativePath);

    PackageTrackingCatalog catalog = CreatePackageTrackingCatalogForSource(source);

    SearchRequest request;
    request.Filters.emplace_back(PackageMatchField::Id, MatchType::Exact, manifest.Id);

    catalog.RecordInstall(manifest, manifest.Installers[0], false);

    SearchResult resultBefore = catalog.Search(request);
    REQUIRE(resultBefore.Matches.size() == 1);

    catalog.RecordUninstall(LocIndString{ manifest.Id });

    SearchResult resultAfter = catalog.Search(request);
    REQUIRE(resultAfter.Matches.size() == 0);
}

TEST_CASE("TrackingCatalog_Overlapping_ARP_Range", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    TempFile tempFile{ "repolibtest_tempdb"s, ".db"s };
    INFO("Using temporary file named: " << tempFile.GetPath());

    SourceDetails details;
    Manifest manifest;
    std::string relativePath;
    auto source = SimpleTestSetup(tempFile, details, manifest, relativePath);

    REQUIRE(manifest.Installers.size() >= 2);
    AppsAndFeaturesEntry appEntry{};
    appEntry.DisplayVersion = "1.23";
    manifest.Installers[0].AppsAndFeaturesEntries.emplace_back(appEntry);
    appEntry.DisplayVersion = "1.24";
    manifest.Installers[1].AppsAndFeaturesEntries.emplace_back(appEntry);

    PackageTrackingCatalog catalog = CreatePackageTrackingCatalogForSource(source);

    SearchRequest request;
    request.Filters.emplace_back(PackageMatchField::Id, MatchType::Exact, manifest.Id);

    catalog.RecordInstall(manifest, manifest.Installers[0], false);

    SearchResult resultBefore = catalog.Search(request);
    REQUIRE(resultBefore.Matches.size() == 1);
    REQUIRE(resultBefore.Matches[0].Package->GetAvailable().size() == 1);
    REQUIRE(resultBefore.Matches[0].Package->GetAvailable()[0]->GetLatestVersion()->GetProperty(PackageVersionProperty::Version) ==
        manifest.Version);

    // Change version
    manifest.Version = "99.1.2.3";

    catalog.RecordInstall(manifest, manifest.Installers[0], true);

    SearchResult resultAfter = catalog.Search(request);
    REQUIRE(resultAfter.Matches.size() == 1);
    REQUIRE(resultAfter.Matches[0].Package->GetAvailable().size() == 1);
    REQUIRE(resultAfter.Matches[0].Package->GetAvailable()[0]->GetLatestVersion()->GetProperty(PackageVersionProperty::Version) ==
        manifest.Version);
}

TEST_CASE("TrackingCatalog_Corrupt", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    TempFile tempFile{ "repolibtest_tempdb"s, ".db"s };
    INFO("Using temporary file named: " << tempFile.GetPath());

    SourceDetails details;
    Manifest manifest;
    std::string relativePath;
    auto source = SimpleTestSetup(tempFile, details, manifest, relativePath);

    SearchRequest request;
    request.Filters.emplace_back(PackageMatchField::Id, MatchType::Exact, manifest.Id);

    std::filesystem::path catalogFile;

    {
        // Add data to initial database
        PackageTrackingCatalog catalog = CreatePackageTrackingCatalogForSource(source);

        SearchResult resultBefore = catalog.Search(request);
        REQUIRE(resultBefore.Matches.size() == 0);

        catalog.RecordInstall(manifest, manifest.Installers[0], false);

        SearchResult resultAfter = catalog.Search(request);
        REQUIRE(resultAfter.Matches.size() == 1);
        REQUIRE(resultAfter.Matches[0].Package->GetAvailable().size() == 1);

        catalogFile = catalog.GetFilePath();
    }

    {
        std::ofstream file{ catalogFile, std::ios_base::trunc };
        file << "Corrupted!";
    }

    {
        // Open database again after "corruption"
        PackageTrackingCatalog catalog = CreatePackageTrackingCatalogForSource(source);

        // Should not find anything in new database
        SearchResult resultBefore = catalog.Search(request);
        REQUIRE(resultBefore.Matches.size() == 0);
        REQUIRE(std::filesystem::exists(catalogFile.parent_path() / "installed-corrupted.db"));
    }
}

TEST_CASE("TrackingCatalog_LegacyOwnership", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    auto path = test.CreateLegacyCatalog("LegacySource");
    auto source = test.CreateSource("LegacySource");
    {
        auto catalog = CreatePackageTrackingCatalogForSource(source);
        REQUIRE(catalog.GetFilePath() == path);
        auto matches = catalog.Search({}).Matches;
        REQUIRE(matches.size() == 1);
        auto version = matches[0].Package->GetAvailable()[0]->GetLatestVersion();
        REQUIRE(version->GetMetadata().at(PackageVersionMetadata::InstalledType) == "exe");
    }

    {
        auto connection = Connection::Create(path.u8string(), Connection::OpenDisposition::ReadOnly);
        REQUIRE(MetadataTable::GetNamedValue<std::string>(connection, "trackingSourceIdentifier") == "LegacySource");
    }

    auto catalog = CreatePackageTrackingCatalogForSource(source);
    auto manifest = YamlParser::CreateFromPath(TestDataFile{ "Manifest-Good.yaml" });
    catalog.RecordUninstall(LocIndString{ manifest.Id });
    REQUIRE(catalog.Search({}).Matches.empty());
}

TEST_CASE("TrackingCatalog_ConfiguredAliases", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    auto identifiers = GENERATE(
        std::make_pair("a:b"s, "a_b"s),
        std::make_pair("source "s, "source"s),
        std::make_pair("source"s, "SOURCE"s),
        std::make_pair("source-\xC3\x84"s, "source-\xC3\xA4"s));
    const auto& [alias, identifier] = identifiers;
    CAPTURE(alias, identifier);
    auto path = test.CreateLegacyCatalog(identifier);
    test.SetConfiguredIdentifiers(alias, identifier);

    auto source = test.CreateSource(identifier);
    REQUIRE_THROWS_HR(CreatePackageTrackingCatalogForSource(source), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE_THROWS_HR(PackageTrackingCatalog::RemoveForSource(identifier), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE(std::filesystem::exists(path));
    REQUIRE_FALSE(std::filesystem::exists(path.parent_path() / "installed-corrupted.db"));

    auto connection = Connection::Create(path.u8string(), Connection::OpenDisposition::ReadOnly);
    REQUIRE_FALSE(MetadataTable::TryGetNamedValue<std::string>(connection, "trackingSourceIdentifier"));
    auto index = SQLiteIndex::Open(path.u8string(), SQLiteIndex::OpenDisposition::Read);
    REQUIRE(index.Search({}).Matches.size() == 1);
}

TEST_CASE("TrackingCatalog_InvalidIdentifier", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    auto identifiers = GENERATE(std::make_pair("a:b", "a_b"), std::make_pair("source ", "source"));
    const auto& [identifier, storageName] = identifiers;
    auto path = test.CreateLegacyCatalog(storageName);
    auto source = test.CreateSource(identifier);

    REQUIRE_THROWS_HR(CreatePackageTrackingCatalogForSource(source), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_INVALID);
    REQUIRE_THROWS_HR(PackageTrackingCatalog::RemoveForSource(identifier), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_INVALID);
    auto index = SQLiteIndex::Open(path.u8string(), SQLiteIndex::OpenDisposition::Read);
    REQUIRE(index.Search({}).Matches.size() == 1);
}

TEST_CASE("TrackingCatalog_HiddenSourceAlias", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    auto hidden = GetWellKnownSourceDetailsInternal(WellKnownSource::DesktopFrameworks);
    REQUIRE_FALSE(hidden.IsVisible);
    auto identifier = ToLower(hidden.Identifier);
    REQUIRE(identifier != hidden.Identifier);
    auto path = test.CreateLegacyCatalog(identifier);
    auto source = test.CreateSource(identifier);

    REQUIRE_THROWS_HR(CreatePackageTrackingCatalogForSource(source), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE_THROWS_HR(PackageTrackingCatalog::RemoveForSource(identifier), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE(std::filesystem::exists(path));
    auto connection = Connection::Create(path.u8string(), Connection::OpenDisposition::ReadOnly);
    REQUIRE_FALSE(MetadataTable::TryGetNamedValue<std::string>(connection, "trackingSourceIdentifier"));
}

TEST_CASE("TrackingCatalog_UnregisteredCaseAlias", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    auto path = test.CreateLegacyCatalog("CaseSource");
    auto source = test.CreateSource("casesource");

    REQUIRE_THROWS_HR(CreatePackageTrackingCatalogForSource(source), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE_THROWS_HR(PackageTrackingCatalog::RemoveForSource("casesource"), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE(std::filesystem::exists(path));
    REQUIRE_FALSE(std::filesystem::exists(path.parent_path() / "installed-corrupted.db"));

    auto connection = Connection::Create(path.u8string(), Connection::OpenDisposition::ReadOnly);
    REQUIRE_FALSE(MetadataTable::TryGetNamedValue<std::string>(connection, "trackingSourceIdentifier"));
}

TEST_CASE("TrackingCatalog_ShortNameAlias", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    auto path = test.CreateLegacyCatalog("LongTrackingSourceIdentifier");
    DWORD length = GetShortPathNameW(path.parent_path().c_str(), nullptr, 0);
    REQUIRE(length != 0);
    std::wstring shortPath(length, L'\0');
    DWORD written = GetShortPathNameW(path.parent_path().c_str(), shortPath.data(), length);
    REQUIRE(written != 0);
    REQUIRE(written < length);
    shortPath.resize(written);
    auto identifier = ConvertToUTF8(std::filesystem::path{ shortPath }.filename().native());
    if (identifier == path.parent_path().filename().u8string())
    {
        SKIP("The test volume does not generate short directory names");
    }

    auto source = test.CreateSource(identifier);
    REQUIRE_THROWS_HR(CreatePackageTrackingCatalogForSource(source), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE_THROWS_HR(PackageTrackingCatalog::RemoveForSource(identifier), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE(std::filesystem::exists(path));
    auto connection = Connection::Create(path.u8string(), Connection::OpenDisposition::ReadOnly);
    REQUIRE_FALSE(MetadataTable::TryGetNamedValue<std::string>(connection, "trackingSourceIdentifier"));
}

TEST_CASE("TrackingCatalog_RecordedOwner", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    TempFile logFile{ "TrackingCatalog_RecordedOwner", ".log" };
    AppInstaller::ThreadLocalStorage::WingetThreadGlobals threadGlobals;
    auto previousThreadGlobals = threadGlobals.SetForCurrentThread();
    auto& logger = AppInstaller::Logging::Log();
    logger.SetEnabledChannels(AppInstaller::Logging::Channel::Repo);
    logger.SetLevel(AppInstaller::Logging::Level::Error);
    AppInstaller::Logging::FileLogger::Add(logFile.GetPath());
    bool unsupportedSchema = GENERATE(false, true);
    CAPTURE(unsupportedSchema);
    auto path = test.CreateLegacyCatalog("Source");
    {
        auto connection = Connection::Create(path.u8string(), Connection::OpenDisposition::ReadWrite);
        MetadataTable::SetNamedValue(connection, "trackingSourceIdentifier", "AnotherSource"s);
        if (unsupportedSchema)
        {
            MetadataTable::SetNamedValue(connection, AppInstaller::SQLite::s_MetadataValueName_MajorVersion, 999);
        }
    }

    auto source = test.CreateSource("Source");
    if (unsupportedSchema)
    {
        REQUIRE_THROWS_HR(CreatePackageTrackingCatalogForSource(source), HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED));
    }
    else
    {
        try
        {
            CreatePackageTrackingCatalogForSource(source);
            FAIL("A catalog owned by another source was opened");
        }
        catch (const wil::ResultException& e)
        {
            REQUIRE(e.GetErrorCode() == APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
            REQUIRE_FALSE(e.GetFailureInfo().pszMessage && *e.GetFailureInfo().pszMessage);
        }
    }
    REQUIRE_THROWS_HR(PackageTrackingCatalog::RemoveForSource("Source"), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE(std::filesystem::exists(path));
    REQUIRE_FALSE(std::filesystem::exists(path.parent_path() / "installed-corrupted.db"));
    auto connection = Connection::Create(path.u8string(), Connection::OpenDisposition::ReadOnly);
    REQUIRE(MetadataTable::GetNamedValue<std::string>(connection, "trackingSourceIdentifier") == "AnotherSource");

    logger.RemoveLogger(AppInstaller::Logging::FileLogger::GetNameForPath(logFile.GetPath()));
    std::ifstream logStream{ logFile.GetPath(), std::ios::binary };
    const auto logContents = ReadEntireStream(logStream);
    REQUIRE(logContents.find("Tracking database belongs to AnotherSource, not Source") != std::string::npos);
}

TEST_CASE("TrackingCatalog_InternalOwner", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    auto internal = test.CreateSource("*InternalSource");
    std::filesystem::path path;
    {
        auto catalog = CreatePackageTrackingCatalogForSource(internal);
        path = catalog.GetFilePath();
        auto manifest = YamlParser::CreateFromPath(TestDataFile{ "Manifest-Good.yaml" });
        catalog.RecordInstall(manifest, manifest.Installers[0], false);
    }

    auto external = test.CreateSource("_InternalSource");
    REQUIRE_THROWS_HR(CreatePackageTrackingCatalogForSource(external), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE_THROWS_HR(PackageTrackingCatalog::RemoveForSource("_InternalSource"), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE(CreatePackageTrackingCatalogForSource(internal).Search({}).Matches.size() == 1);

    PackageTrackingCatalog::RemoveForSource("*InternalSource");
    REQUIRE_FALSE(std::filesystem::exists(path));
}

TEST_CASE("TrackingCatalog_AliasesShareLock", "[tracking_catalog][SourceIdentity]")
{
    TrackingIdentityTest test;
    auto path = test.CreateLegacyCatalog("CaseSource");
    auto identifier = GENERATE("CaseSource", "casesource");
    bool remove = GENERATE(false, true);
    CAPTURE(identifier, remove);

    AppInstaller::ProgressCallback mainProgress;
    AppInstaller::Synchronization::CrossProcessLock lock{ "PackageTrackingCatalog" };
    REQUIRE(lock.Acquire(mainProgress));
    TrackingLockProgress progress;

    auto result = std::async(std::launch::async, [&]()
    {
        SourceDetails details;
        details.Type = PackageTrackingCatalogSourceFactory::Type();
        details.Data = identifier;
        auto factory = PackageTrackingCatalogSourceFactory::Create();
        if (remove)
        {
            return factory->Remove(details, progress);
        }
        return static_cast<bool>(factory->Create(details)->Open(progress));
    });
    auto cleanup = wil::scope_exit([&]()
    {
        progress.Cancelled = true;
        lock.Release();
    });

    REQUIRE(progress.Waiting.wait(5000));
    REQUIRE(result.wait_for(std::chrono::milliseconds{ 0 }) == std::future_status::timeout);
    progress.Cancelled = true;
    REQUIRE(result.wait_for(std::chrono::seconds{ 5 }) == std::future_status::ready);
    REQUIRE_FALSE(result.get());
    REQUIRE(std::filesystem::exists(path));
}
