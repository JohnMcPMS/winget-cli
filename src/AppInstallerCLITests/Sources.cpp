// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#include "pch.h"
#include "TestCommon.h"
#include "TestHooks.h"
#include "TestSettings.h"
#include "TestSource.h"

#include <AppInstallerDateTime.h>
#include <AppInstallerRuntime.h>
#include <AppInstallerStrings.h>
#include <AppInstallerErrors.h>
#include <winget/Settings.h>
#include <SourceList.h>
#include <Microsoft/ConfigurableTestSourceFactory.h>

using namespace TestCommon;
using namespace AppInstaller;
using namespace AppInstaller::Runtime;
using namespace AppInstaller::Repository;
using namespace AppInstaller::Settings;
using namespace AppInstaller::Utility;

// Duplicating here because a change to these values in the product *REALLY* needs to be thought through.
using namespace std::string_literals;
using namespace std::string_view_literals;

constexpr size_t c_DefaultSourceCount = 3;

constexpr std::string_view s_SourcesYaml_Sources = "Sources"sv;
constexpr std::string_view s_SourcesYaml_Source_Name = "Name"sv;
constexpr std::string_view s_SourcesYaml_Source_Type = "Type"sv;
constexpr std::string_view s_SourcesYaml_Source_Arg = "Arg"sv;
constexpr std::string_view s_SourcesYaml_Source_Data = "Data"sv;
constexpr std::string_view s_SourcesYaml_Source_TrustLevel = "TrustLevel"sv;
constexpr std::string_view s_SourcesYaml_Source_Explicit = "Explicit"sv;
constexpr std::string_view s_SourcesYaml_Source_LastUpdate = "LastUpdate"sv;

constexpr std::string_view s_EmptySources = R"(
Sources:
)"sv;

constexpr std::string_view s_DefaultSourcesTombstoned = R"(
Sources:
  - Name: winget
    Type: ""
    Arg: ""
    Data: ""
    IsTombstone: true
  - Name: msstore
    Type: ""
    Arg: ""
    Data: ""
    IsTombstone: true
  - Name: winget-font
    Type: ""
    Arg: ""
    Data: ""
    IsTombstone: true
)"sv;

constexpr std::string_view s_SingleSource = R"(
Sources:
  - Name: testName
    Identifier: testName
    Type: testType
    Arg: testArg
    Data: testData
    IsTombstone: false
)"sv;

constexpr std::string_view s_SingleSourceOverride = R"(
Sources:
  - Name: winget-font
    Type: ""
    Arg: ""
    Data: ""
    IsTombstone: false
    IsOverride: true
    Explicit: false
    Priority: 12
)"sv;

constexpr std::string_view s_WingetTombstoned = R"(
Sources:
  - Name: winget
    Type: ""
    Arg: ""
    Data: ""
    IsTombstone: true
)"sv;

constexpr std::string_view s_WingetDefaultMetadata = R"(
Sources:
  - Name: winget
    LastUpdate: 100
)"sv;

constexpr std::string_view s_WingetFontOverrideMetadata = R"(
Sources:
  - Name: winget-font
    LastUpdate: 100
)"sv;

constexpr std::string_view s_SingleSourceMetadata = R"(
Sources:
  - Name: testName
    LastUpdate: 100
)"sv;

constexpr std::string_view s_SingleSourceMetadataUpdate = R"(
Sources:
  - Name: testName
    LastUpdate: 101
)"sv;

constexpr std::string_view s_DoubleSource = R"(
Sources:
  - Name: testName
    Identifier: testName
    Type: testType
    Arg: testArg
    Data: testData
    IsTombstone: false
  - Name: testName2
    Identifier: testName2
    Type: testType
    Arg: testArg2
    Data: testData2
    IsTombstone: false
)"sv;

constexpr std::string_view s_DoubleSourceMetadata = R"(
Sources:
  - Name: testName
    LastUpdate: 100
  - Name: testName2
    LastUpdate: 200
)"sv;

constexpr std::string_view s_ThreeSources = R"(
Sources:
  - Name: testName
    Identifier: testName
    Type: testType
    Arg: testArg
    Data: testData
    IsTombstone: false
    Priority: 1
  - Name: testName2
    Identifier: testName2
    Type: testType2
    Arg: testArg2
    Data: testData2
    IsTombstone: false
    Priority: 5
  - Name: testName3
    Identifier: testName3
    Type: testType3
    Arg: testArg3
    Data: testData3
    IsTombstone: false
    Priority: 3
  - Name: winget
    Type: ""
    Arg: ""
    Data: ""
    IsTombstone: true
  - Name: msstore
    Type: ""
    Arg: ""
    Data: ""
    IsTombstone: true
  - Name: winget-font
    Type: ""
    Arg: ""
    Data: ""
    IsTombstone: true
)"sv;

constexpr std::string_view s_ThreeSourcesMetadata = R"(
Sources:
  - Name: testName
    LastUpdate: 0
  - Name: testName2
    LastUpdate: 1
  - Name: testName3
    LastUpdate: 2
)"sv;

constexpr std::string_view s_SingleSource_MissingArg = R"(
Sources:
  - Name: testName
    Type: testType
    Data: testData
    IsTombstone: false
)"sv;

constexpr std::string_view s_TwoSource_AggregateSourceTest = R"(
Sources:
  - Name: winget
    Identifier: winget
    Type: testType
    Arg: testArg
    Data: testData
    IsTombstone: false
  - Name: msstore
    Identifier: msstore
    Type: testType
    Arg: testArg
    Data: testData
    IsTombstone: false
)"sv;

constexpr std::string_view s_DefaultSourceAsUserSource = R"(
Sources:
  - Name: not-winget
    Type: Microsoft.PreIndexed.Package
    Arg: https://cdn.winget.microsoft.com/cache
    Data: Microsoft.Winget.Source_8wekyb3d8bbwe
    IsTombstone: false
)"sv;

constexpr std::string_view s_UserSourceNamedLikeDefault = R"(
Sources:
  - Name: winget
    Identifier: winget
    Type: testType
    Arg: testArg
    Data: testData
    IsTombstone: false
)"sv;

constexpr std::string_view s_SingleSource_AllProperties= R"(
Sources:
  - Name: testName
    Identifier: testName
    Type: testType
    Arg: testArg
    Data: testData
    IsTombstone: false
    TrustLevel: 3
    Explicit: true
    Priority: 1
)"sv;

namespace
{
    // Helper to create a simple source.
    struct SourcesTestSource : public TestSource
    {
        SourcesTestSource() = default;
        SourcesTestSource(const SourceDetails& details)
        {
            Details = details;
        }

        static std::shared_ptr<ISource> Create(const SourceDetails& details)
        {
            // using return std::make_shared<TestSource>(details); will crash the x86 test during destruction.
            return std::shared_ptr<ISource>(new SourcesTestSource(details));
        }

        SearchResult Search(const SearchRequest&) const override
        {
            SearchResult result;
            PackageMatchFilter testMatchFilter1{ PackageMatchField::Id, MatchType::Exact, "test" };
            PackageMatchFilter testMatchFilter2{ PackageMatchField::Name, MatchType::Exact, "test" };
            PackageMatchFilter testMatchFilter3{ PackageMatchField::Id, MatchType::CaseInsensitive, "test" };
            result.Matches.emplace_back(nullptr, testMatchFilter1);
            result.Matches.emplace_back(nullptr, testMatchFilter2);
            result.Matches.emplace_back(nullptr, testMatchFilter3);
            return result;
        }
    };

    // Failing source for use with s_TwoSource_AggregateSourceTest
    struct FailingSourcesTestSource : public TestSource
    {
        static constexpr HRESULT FailingHR = 0xBADDAD0D;

        FailingSourcesTestSource() = default;
        FailingSourcesTestSource(const SourceDetails& details)
        {
            Details = details;
        }

        static std::shared_ptr<ISource> CreateFailWinget(const SourceDetails& details)
        {
            if (details.Name == "winget")
            {
                THROW_HR(FailingHR);
            }

            return std::shared_ptr<ISource>(new FailingSourcesTestSource(details));
        }

        static std::shared_ptr<ISource> CreateFailAll(const SourceDetails&)
        {
            THROW_HR(FailingHR);
        }
    };

    void RequireDefaultSourcesAt(const std::vector<SourceDetails>& sources, size_t index)
    {
        REQUIRE(sources.size() >= index + c_DefaultSourceCount);

        for (size_t i = index; i < sources.size(); ++i)
        {
            INFO(i);
            REQUIRE(sources[i].Origin == SourceOrigin::Default);
        }
    }
}


TEST_CASE("RepoSources_CheckAndValidateExternalSourceIdentifier", "[sources][SourceIdentity]")
{
    const std::vector<std::string> invalidIdentifiers{
        "", "*PredefinedInstalledSource", "*Tracking", "*CustomSource",
        ".", "..", "CON", "con.txt", "NUL", "COM1", "LPT9.txt",
        "COM\xC2\xB9", "LPT\xC2\xB2.txt",
        "source/name", "source\\name", "source:name", "source:{0}", "source|name",
        "source?name", "source*name", "source<name", "source>name", "source\"name",
        "source ", "source.", "source. ", " ",
        std::string{ "source\0name", 11 }, "source\nname", "\xFF",
        std::string(256, 'a'), std::string(254, 'a') + "\xF0\x9F\x98\x80"
    };
    for (const auto& identifier : invalidIdentifiers)
    {
        CAPTURE(identifier);
        REQUIRE_FALSE(CheckExternalSourceIdentifier(identifier));
        REQUIRE_THROWS_HR(ValidateExternalSourceIdentifier(identifier), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_INVALID);
    }

    const std::vector<std::string> validIdentifiers{
        "Source123", "Microsoft.Winget.Source_8wekyb3d8bbwe", "StoreEdgeFD",
        "Source.With.MixedCase", "source name", "source..name", "COM10", "T\xC3\xA9st",
        std::string(255, 'a'), std::string(253, 'a') + "\xF0\x9F\x98\x80"
    };
    for (const auto& identifier : validIdentifiers)
    {
        CAPTURE(identifier);
        REQUIRE(CheckExternalSourceIdentifier(identifier));
        REQUIRE_NOTHROW(ValidateExternalSourceIdentifier(identifier));
    }
}

TEST_CASE("RepoSources_StorageEquivalence", "[sources][SourceIdentity]")
{
    REQUIRE(SourceIdentifiersHaveEquivalentStorage("a:b", "a_b"));
    REQUIRE(SourceIdentifiersHaveEquivalentStorage("source ", "source"));
    REQUIRE(SourceIdentifiersHaveEquivalentStorage("source", "SOURCE"));
    REQUIRE(SourceIdentifiersHaveEquivalentStorage("source-\xC3\x84", "source-\xC3\xA4"));
    REQUIRE_FALSE(SourceIdentifiersHaveEquivalentStorage("source-\xC3\x9F", "source-ss"));
    REQUIRE_FALSE(SourceIdentifiersHaveEquivalentStorage("source-one", "source-two"));
}

TEST_CASE("RepoSources_InternalIdentifiers", "[sources][SourceIdentity]")
{
    Source installed{ PredefinedSource::Installed };
    REQUIRE(installed.GetIdentifier() == "*PredefinedInstalledSource");

    auto testSource = std::make_shared<TestSource>();
    Source internal{ testSource };
    REQUIRE(internal.GetIdentifier() == testSource->Details.Identifier);
    REQUIRE(internal.GetIdentifier().front() == '*');
}

TEST_CASE("RepoSources_InvalidIdentifierRecovery", "[sources][SourceIdentity]")
{
    GroupPolicyTestOverride policies;
    auto type = GENERATE("Microsoft.Rest", "Microsoft.PreIndexed.Package");
    std::ostringstream setting;
    setting <<
        "Sources:\n"
        "  - Name: IdentifierValidation\n"
        "    Type: " << type << "\n"
        "    Arg: https://source-identifier.test\n"
        "    Data: Source_8wekyb3d8bbwe\n"
        "    Identifier: \"*PredefinedInstalledSource\"\n"
        "    IsTombstone: false\n";
    SetSetting(Stream::UserSources, setting.str());

    auto sources = Source::GetCurrentSources();
    auto source = std::find_if(sources.begin(), sources.end(), [](const auto& details)
    {
        return details.Name == "IdentifierValidation";
    });
    REQUIRE(source != sources.end());
    REQUIRE(source->Identifier == "*PredefinedInstalledSource");
    REQUIRE(Source::DropSource(source->Name));
    REQUIRE_FALSE(Source{ "IdentifierValidation" });
}

TEST_CASE("RepoSources_UserSettingDoesNotExist", "[sources]")
{
    RemoveSetting(Stream::UserSources);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount);
    RequireDefaultSourcesAt(sources, 0);
}

TEST_CASE("RepoSources_EmptySourcesList", "[sources]")
{
    SetSetting(Stream::UserSources, s_EmptySources);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount);
    RequireDefaultSourcesAt(sources, 0);
}

TEST_CASE("RepoSources_DefaultSourcesTombstoned", "[sources]")
{
    SetSetting(Stream::UserSources, s_DefaultSourcesTombstoned);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.empty());
}


TEST_CASE("RepoSources_DefaultSourceOverride", "[sources]")
{
    SetSetting(Stream::UserSources, s_EmptySources);

    // Default font has explicit to true.
    // Font is at index 2 as it is the third one added.
    auto beforeOverride = GetSources();
    REQUIRE(beforeOverride.size() == c_DefaultSourceCount);
    REQUIRE(beforeOverride[2].Name == "winget-font");
    REQUIRE(beforeOverride[2].Arg == "https://cdn.winget.microsoft.com/fonts");
    REQUIRE(beforeOverride[2].Data == "Microsoft.Winget.Fonts.Source_8wekyb3d8bbwe");
    REQUIRE(beforeOverride[2].Type == "Microsoft.PreIndexed.Package");
    REQUIRE(beforeOverride[2].Origin == SourceOrigin::Default);
    REQUIRE(beforeOverride[2].Explicit == true);
    REQUIRE(beforeOverride[2].Priority == 0);

    SetSetting(Stream::UserSources, s_SingleSourceOverride);
    auto afterOverride = GetSources();

    // The override will change the index value as the Default will be replaced by the override.
    // User sources have higher priority so the override will be at index 0.
    // We expect the same count, and the Name, Arg, Data, and Type properties to all be identical.
    // Only the name is defined in the override setting so all others should be properly populated.
    REQUIRE(afterOverride.size() == c_DefaultSourceCount);
    REQUIRE(afterOverride[0].Name == beforeOverride[2].Name);
    REQUIRE(afterOverride[0].Arg == beforeOverride[2].Arg);
    REQUIRE(afterOverride[0].Data == beforeOverride[2].Data);
    REQUIRE(afterOverride[0].Type == beforeOverride[2].Type);

    // The only properties we expect to be different are the Origin, which is now User, and Explicit.
    REQUIRE(afterOverride[0].Origin == SourceOrigin::User);
    REQUIRE(afterOverride[0].Explicit == false);
    REQUIRE(afterOverride[0].Priority == 12);
}

TEST_CASE("RepoSources_SingleSource", "[sources][SourceIdentity]")
{
    SetSetting(Stream::UserSources, s_SingleSource);
    RemoveSetting(Stream::SourcesMetadata);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount + 1);

    REQUIRE(sources[0].Name == "testName");
    REQUIRE(sources[0].Type == "testType");
    REQUIRE(sources[0].Arg == "testArg");
    REQUIRE(sources[0].Data == "testData");
    REQUIRE(sources[0].Origin == SourceOrigin::User);
    REQUIRE(sources[0].LastUpdateTime == ConvertUnixEpochToSystemClock(0));

    RequireDefaultSourcesAt(sources, 1);
}

TEST_CASE("RepoSources_SingleSource_AllProperties", "[sources][SourceIdentity]")
{
    SetSetting(Stream::UserSources, s_SingleSource_AllProperties);
    RemoveSetting(Stream::SourcesMetadata);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount + 1);

    REQUIRE(sources[0].Name == "testName");
    REQUIRE(sources[0].Type == "testType");
    REQUIRE(sources[0].Arg == "testArg");
    REQUIRE(sources[0].Data == "testData");
    REQUIRE(sources[0].Origin == SourceOrigin::User);
    REQUIRE(sources[0].Explicit == true);
    REQUIRE(sources[0].Priority == 1);
    REQUIRE(WI_IsFlagSet(sources[0].TrustLevel, SourceTrustLevel::Trusted));
    REQUIRE(WI_IsFlagSet(sources[0].TrustLevel, SourceTrustLevel::StoreOrigin));
    REQUIRE(sources[0].LastUpdateTime == ConvertUnixEpochToSystemClock(0));

    RequireDefaultSourcesAt(sources, 1);
}

TEST_CASE("RepoSources_ThreeSources", "[sources][SourceIdentity]")
{
    GroupPolicyTestOverride policies;
    policies.SetState(TogglePolicy::Policy::ExperimentalFeatures, GENERATE(PolicyState::NotConfigured, PolicyState::Disabled));

    SetSetting(Stream::UserSources, s_ThreeSources);
    SetSetting(Stream::SourcesMetadata, s_ThreeSourcesMetadata);

    const char* suffixStrings[3] = { "", "2", "3" };
    size_t suffix[3] = { 1, 2, 0 };

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == 3);

    for (size_t index = 0; index < 3; ++index)
    {
        size_t i = suffix[index];

        INFO("Source #" << index << " [" << i << "]");
        REQUIRE(sources[index].Name == "testName"s + suffixStrings[i]);
        REQUIRE(sources[index].Type == "testType"s + suffixStrings[i]);
        REQUIRE(sources[index].Arg == "testArg"s + suffixStrings[i]);
        REQUIRE(sources[index].Data == "testData"s + suffixStrings[i]);
        REQUIRE(sources[index].LastUpdateTime == ConvertUnixEpochToSystemClock(i));
        REQUIRE(sources[index].Origin == SourceOrigin::User);
    }
}

TEST_CASE("RepoSources_InvalidYAML", "[sources]")
{
    SetSetting(Stream::UserSources, "Name: Value : BAD");

    REQUIRE_NOTHROW(GetSources());
}

TEST_CASE("RepoSources_MissingField", "[sources]")
{
    SetSetting(Stream::UserSources, s_SingleSource_MissingArg);

    REQUIRE_NOTHROW(GetSources());
}

TEST_CASE("RepoSources_AddIdentifierCollision", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    const std::string existingIdentifier = GENERATE("SourceIdentity", "sourceidentity", "source:name", "*Internal", "source-\xC3\x84");
    const std::string candidateIdentifier = existingIdentifier == "source:name" ? "source_name" :
        existingIdentifier == "*Internal" ? "_Internal" :
        existingIdentifier == "source-\xC3\x84" ? "source-\xC3\xA4" : "SourceIdentity";
    CAPTURE(existingIdentifier, candidateIdentifier);
    std::ostringstream settings;
    settings << "Sources:\n  - Name: Existing\n    Type: Microsoft.Rest\n    Arg: https://existing.test\n"
        "    Data: \"\"\n    Identifier: \"" << existingIdentifier << "\"\n    IsTombstone: false\n";
    SetSetting(Stream::UserSources, settings.str());
    SetSetting(Stream::SourcesMetadata, s_SingleSourceMetadata);

    TestSourceFactory factory{ SourcesTestSource::Create };
    auto cleanup = wil::scope_exit([] { TestHook_ClearSourceFactoryOverrides(); });
    bool published = false;
    factory.OnPrepareAdd = [&](SourceDetails& details) { details.Identifier = candidateIdentifier; };
    factory.OnAdd = [&](SourceDetails&) { published = true; };
    TestHook_SetSourceFactoryOverride("candidateType", factory);
    SourceDetails candidate;
    candidate.Name = "Candidate";
    candidate.Type = "candidateType";
    candidate.Arg = "candidateArg";
    ProgressCallback progress;

    REQUIRE_THROWS_HR(AddSource(candidate, progress), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE_FALSE(published);
    REQUIRE(ReadEntireStream(*Stream{ Stream::UserSources }.Get()) == settings.str());
    REQUIRE(ReadEntireStream(*Stream{ Stream::SourcesMetadata }.Get()) == s_SingleSourceMetadata);
}

TEST_CASE("RepoSources_ProtectedIdentity", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    auto known = GENERATE(WellKnownSource::WinGet, WellKnownSource::MicrosoftStore, WellKnownSource::DesktopFrameworks, WellKnownSource::WinGetFont);
    const bool disabledByPolicy = GENERATE(false, true);
    if (disabledByPolicy)
    {
        environment.Policies.SetState(TogglePolicy::Policy::DefaultSource, PolicyState::Disabled);
        environment.Policies.SetState(TogglePolicy::Policy::MSStoreSource, PolicyState::Disabled);
        environment.Policies.SetState(TogglePolicy::Policy::FontSource, PolicyState::Disabled);
    }
    SetSetting(Stream::UserSources, s_DefaultSourcesTombstoned);
    SourceList sourceList;
    auto protectedSource = GetWellKnownSourceDetailsInternal(known);
    SourceDetails candidate;
    candidate.Name = "Candidate";
    candidate.Type = "candidateType";
    candidate.Arg = "candidateArg";

    TestSourceFactory factory{ SourcesTestSource::Create };
    auto cleanup = wil::scope_exit([] { TestHook_ClearSourceFactoryOverrides(); });
    bool published = false;
    factory.OnPrepareAdd = [&](SourceDetails& details) { details.Identifier = protectedSource.Identifier; };
    factory.OnAdd = [&](SourceDetails&) { published = true; };
    TestHook_SetSourceFactoryOverride(candidate.Type, factory);
    ProgressCallback progress;
    REQUIRE_THROWS_HR(AddSource(candidate, progress), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE_FALSE(published);

    if (known != WellKnownSource::DesktopFrameworks)
    {
        protectedSource.Name = "Replacement";
        protectedSource.Origin = SourceOrigin::User;
        REQUIRE_NOTHROW(sourceList.ValidateSourceIdentity(protectedSource));
        REQUIRE_FALSE(sourceList.IsSourceIdentityShared(protectedSource));
    }
}

TEST_CASE("RepoSources_PolicyAndLegacyIdentity", "[sources][groupPolicy][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    SourceDetails candidate;
    candidate.Name = "Candidate";
    candidate.Type = "candidateType";
    candidate.Arg = "candidateArg";
    candidate.Identifier = "SharedIdentity";
    HRESULT expected = APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT;
    bool repairExpected = false;
    SECTION("Group policy ownership")
    {
        SourceFromPolicy policy;
        policy.Name = "Policy";
        policy.Type = "Microsoft.Rest";
        policy.Arg = "https://policy.test";
        policy.Identifier = candidate.Identifier;
        environment.Policies.SetState(TogglePolicy::Policy::AdditionalSources, PolicyState::Enabled);
        environment.Policies.SetValue<ValuePolicy::AdditionalSources>({ policy });
    }
    SECTION("Legacy preindexed identity is repaired without updating source data")
    {
        SetSetting(Stream::UserSources, "Sources:\n  - Name: Legacy\n    Type: Microsoft.PreIndexed.Package\n"
            "    Arg: unused\n    Data: SharedIdentity\n    IsTombstone: false\n");
        repairExpected = true;
    }
    SECTION("Missing policy identity is not repaired")
    {
        SourceFromPolicy policy;
        policy.Name = "Policy";
        policy.Type = "Microsoft.PreIndexed.Package";
        policy.Arg = "unused";
        policy.Data = candidate.Identifier;
        environment.Policies.SetState(TogglePolicy::Policy::AdditionalSources, PolicyState::Enabled);
        environment.Policies.SetValue<ValuePolicy::AdditionalSources>({ policy });
        expected = APPINSTALLER_CLI_ERROR_SOURCE_DATA_MISSING;
    }
    SECTION("Unresolved legacy REST source blocks an unprovable assignment")
    {
        SetSetting(Stream::UserSources, "Sources:\n  - Name: Legacy\n    Type: Microsoft.Rest\n"
            "    Arg: https://legacy.test\n    Data: \"\"\n    IsTombstone: false\n");
        expected = APPINSTALLER_CLI_ERROR_SOURCE_DATA_MISSING;
    }
    SECTION("Unsupported source type still owns its saved identifier")
    {
        SetSetting(Stream::UserSources, "Sources:\n  - Name: Unsupported\n    Type: Unsupported.Type\n"
            "    Arg: unused\n    Data: \"\"\n    Identifier: SharedIdentity\n    IsTombstone: false\n");
    }

    TestSourceFactory factory{ SourcesTestSource::Create };
    auto cleanup = wil::scope_exit([] { TestHook_ClearSourceFactoryOverrides(); });
    bool published = false;
    factory.OnPrepareAdd = [&](SourceDetails& details) { details.Identifier = candidate.Identifier; };
    factory.OnAdd = [&](SourceDetails&) { published = true; };
    TestHook_SetSourceFactoryOverride(candidate.Type, factory);
    ProgressCallback progress;
    auto settingsBefore = ReadEntireStream(*Stream{ Stream::UserSources }.Get());
    REQUIRE_THROWS_HR(AddSource(candidate, progress), expected);
    REQUIRE_FALSE(published);
    if (repairExpected)
    {
        SourceList repaired;
        auto legacy = repaired.GetCurrentSource("Legacy");
        REQUIRE(legacy != nullptr);
        REQUIRE(legacy->Identifier == candidate.Identifier);
        REQUIRE(legacy->Data == candidate.Identifier);
    }
    else
    {
        REQUIRE(ReadEntireStream(*Stream{ Stream::UserSources }.Get()) == settingsBefore);
    }
}

TEST_CASE("RepoSources_RepairSourceIdentifiersRetry", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    const std::string change = GENERATE("unchanged", "changed", "removed", "identified");
    CAPTURE(change);
    std::string authoritative = "  - Name: Authoritative\n    Type: legacyType\n    Arg: unused\n"
        "    Data: untouched\n    Identifier: SavedIdentity\n    IsTombstone: false\n";
    SetSetting(Stream::UserSources, "Sources:\n  - Name: Legacy\n    Type: legacyType\n"
        "    Arg: unused\n    Data: OriginalIdentity\n    IsTombstone: false\n" + authoritative);
    std::string changedSettings = "Sources:\n";
    if (change != "removed")
    {
        changedSettings += "  - Name: Legacy\n    Type: legacyType\n"
            "    Arg: unused\n    Data: " + std::string{ change == "changed" ? "ChangedIdentity" : "OriginalIdentity" } +
            "\n    IsTombstone: false\n";
        if (change == "identified")
        {
            changedSettings += "    Identifier: ConcurrentIdentity\n";
        }
    }
    changedSettings += authoritative + "  - Name: Concurrent\n    Type: otherType\n    Arg: unused\n"
        "    Data: opaque\n    Identifier: SharedIdentity\n    IsTombstone: false\n";
    std::string metadata = "Sources:\n  - Name: Legacy\n    LastUpdate: 100\n";
    SetSetting(Stream::SourcesMetadata, metadata);

    TestSourceFactory legacyFactory{ SourcesTestSource::Create };
    int resolutions = 0;
    legacyFactory.OnGetSourceIdentifier = [&](const SourceDetails& details)
    {
        if (++resolutions == 1)
        {
            SetSetting(Stream::UserSources, changedSettings);
        }
        return details.Data;
    };
    TestHook_SetSourceFactoryOverride("legacyType", legacyFactory);
    TestSourceFactory candidateFactory{ SourcesTestSource::Create };
    bool published = false;
    candidateFactory.OnPrepareAdd = [](SourceDetails& details) { details.Identifier = "SharedIdentity"; };
    candidateFactory.OnAdd = [&](SourceDetails&) { published = true; };
    TestHook_SetSourceFactoryOverride("candidateType", candidateFactory);
    Source candidate{ "Candidate", "unused", "candidateType", SourceTrustLevel::None, {} };
    ProgressCallback progress;

    HRESULT expected = change == "changed" ? APPINSTALLER_CLI_ERROR_SOURCE_DATA_MISSING : APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT;
    REQUIRE_THROWS_HR(candidate.Add(progress), expected);
    REQUIRE_FALSE(published);
    SourceList repaired;
    auto legacy = repaired.GetCurrentSource("Legacy");
    if (change == "removed")
    {
        REQUIRE(legacy == nullptr);
    }
    else
    {
        REQUIRE(legacy != nullptr);
        REQUIRE(legacy->Identifier == (change == "changed" ? "" :
            change == "identified" ? "ConcurrentIdentity" : "OriginalIdentity"));
        REQUIRE(legacy->Data == (change == "changed" ? "ChangedIdentity" : "OriginalIdentity"));
    }
    if (change != "unchanged")
    {
        REQUIRE(ReadEntireStream(*Stream{ Stream::UserSources }.Get()) == changedSettings);
    }
    auto saved = repaired.GetCurrentSource("Authoritative");
    REQUIRE(saved != nullptr);
    REQUIRE(saved->Identifier == "SavedIdentity");
    REQUIRE(saved->Data == "untouched");
    auto concurrent = repaired.GetCurrentSource("Concurrent");
    REQUIRE(concurrent != nullptr);
    REQUIRE(concurrent->Identifier == "SharedIdentity");
    REQUIRE(ReadEntireStream(*Stream{ Stream::SourcesMetadata }.Get()) == metadata);
}

TEST_CASE("RepoSources_RepairSourceIdentifiersRejectsInvalidIdentifier", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    const std::string settings = "Sources:\n  - Name: Legacy\n    Type: legacyType\n"
        "    Arg: unused\n    Data: OriginalIdentity\n    IsTombstone: false\n";
    SetSetting(Stream::UserSources, settings);
    SourceList sourceList;
    auto legacy = sourceList.GetCurrentSource("Legacy");
    REQUIRE(legacy != nullptr);
    SourceDetails repair = *legacy;
    repair.Identifier = "invalid/source";

    REQUIRE_THROWS_HR(sourceList.RepairSourceIdentifiers({ repair }), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_INVALID);
    REQUIRE(sourceList.GetCurrentSource("Legacy")->Identifier.empty());
    REQUIRE(ReadEntireStream(*Stream{ Stream::UserSources }.Get()) == settings);
    REQUIRE_FALSE(Stream{ Stream::SourcesMetadata }.Get());
}

TEST_CASE("RepoSources_IdentifierCollisionOnSettingsRetry", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    TestSourceFactory factory{ SourcesTestSource::Create };
    auto cleanup = wil::scope_exit([] { TestHook_ClearSourceFactoryOverrides(); });
    factory.OnPrepareAdd = [](SourceDetails& details) { details.Identifier = "SharedIdentity"; };
    std::string changedSettings = "Sources:\n  - Name: Concurrent\n    Type: Microsoft.Rest\n"
        "    Arg: https://concurrent.test\n    Data: \"\"\n    Identifier: SharedIdentity\n    IsTombstone: false\n";
    factory.OnAdd = [&](SourceDetails&) { SetSetting(Stream::UserSources, changedSettings); };
    TestHook_SetSourceFactoryOverride("candidateType", factory);
    SourceDetails candidate;
    candidate.Name = "Candidate";
    candidate.Type = "candidateType";
    candidate.Arg = "candidateArg";
    ProgressCallback progress;
    REQUIRE_THROWS_HR(AddSource(candidate, progress), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE(ReadEntireStream(*Stream{ Stream::UserSources }.Get()) == changedSettings);
    REQUIRE_FALSE(Stream{ Stream::SourcesMetadata }.Get());
}

TEST_CASE("RepoSources_PreparationPreservesEstablishedIdentity", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    std::string type{ AppInstaller::Repository::Microsoft::ConfigurableTestSourceFactory::Type() };
    Source candidate{ "Candidate", "{}", type, SourceTrustLevel::None, {} };
    auto identifier = candidate.GetIdentifier();
    TestSourceFactory factory{ SourcesTestSource::Create };
    bool published = false;
    factory.OnPrepareAdd = [](SourceDetails& details) { details.Identifier = "ChangedIdentity"; };
    factory.OnAdd = [&](SourceDetails&) { published = true; };
    TestHook_SetSourceFactoryOverride(type, factory);
    ProgressCallback progress;

    REQUIRE_THROWS_HR(candidate.Add(progress), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE(candidate.GetIdentifier() == identifier);
    REQUIRE_FALSE(published);
    REQUIRE(SourceList{}.GetSource("Candidate") == nullptr);
}

TEST_CASE("RepoSources_UpdateIdentifierCollision", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    const bool background = GENERATE(false, true);
    SetSetting(Stream::UserSources, "Sources:\n  - Name: Owner\n    Type: candidateType\n    Arg: owner\n"
        "    Data: \"\"\n    Identifier: SharedIdentity\n    IsTombstone: false\n"
        "  - Name: Other\n    Type: Microsoft.Rest\n    Arg: https://other.test\n"
        "    Data: \"\"\n    Identifier: sharedidentity\n    IsTombstone: false\n");
    TestSourceFactory factory{ SourcesTestSource::Create };
    bool updated = false;
    factory.ShouldUpdateBeforeOpenResult = background;
    factory.OnUpdate = [&](const SourceDetails&) { updated = true; };
    TestHook_SetSourceFactoryOverride("candidateType", factory);
    Source owner{ "Owner" };
    ProgressCallback progress;

    auto failures = background ? owner.Open(progress) : owner.Update(progress);
    REQUIRE(failures.size() == 1);
    REQUIRE(failures[0].Name == "Owner");
    REQUIRE_FALSE(updated);
    REQUIRE_FALSE(Stream{ Stream::SourcesMetadata }.Get());
}

TEST_CASE("RepoSources_ChangedLegacyIdentityOnSettingsRetry", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    SetSetting(Stream::UserSources, "Sources:\n  - Name: Legacy\n    Type: Microsoft.PreIndexed.Package\n"
        "    Arg: unused\n    Data: OriginalIdentity\n    IsTombstone: false\n");
    std::string changedSettings = "Sources:\n  - Name: Legacy\n    Type: Microsoft.PreIndexed.Package\n"
        "    Arg: unused\n    Data: SharedIdentity\n    IsTombstone: false\n";
    TestSourceFactory factory{ SourcesTestSource::Create };
    factory.OnPrepareAdd = [](SourceDetails& details) { details.Identifier = "SharedIdentity"; };
    factory.OnAdd = [&](SourceDetails&) { SetSetting(Stream::UserSources, changedSettings); };
    TestHook_SetSourceFactoryOverride("candidateType", factory);
    Source candidate{ "Candidate", "unused", "candidateType", SourceTrustLevel::None, {} };
    ProgressCallback progress;

    REQUIRE_THROWS_HR(candidate.Add(progress), APPINSTALLER_CLI_ERROR_SOURCE_DATA_MISSING);
    REQUIRE(ReadEntireStream(*Stream{ Stream::UserSources }.Get()) == changedSettings);
    REQUIRE_FALSE(Stream{ Stream::SourcesMetadata }.Get());
}

TEST_CASE("RepoSources_RemoveLegacyDuplicatePreservesOtherOwner", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    SetSetting(Stream::UserSources, "Sources:\n  - Name: First\n    Type: candidateType\n    Arg: first\n"
        "    Data: \"\"\n    Identifier: SharedIdentity\n    IsTombstone: false\n"
        "  - Name: Second\n    Type: candidateType\n    Arg: second\n"
        "    Data: \"\"\n    Identifier: SharedIdentity\n    IsTombstone: false\n");
    TestSourceFactory factory{ SourcesTestSource::Create };
    auto cleanup = wil::scope_exit([] { TestHook_ClearSourceFactoryOverrides(); });
    bool removed = false;
    factory.OnRemove = [&](const SourceDetails&) { removed = true; };
    TestHook_SetSourceFactoryOverride("candidateType", factory);
    ProgressCallback progress;
    REQUIRE(RemoveSource("First", progress));
    REQUIRE_FALSE(removed);
    REQUIRE(SourceList{}.GetSource("First") == nullptr);
    REQUIRE(SourceList{}.GetSource("Second") != nullptr);
    REQUIRE(RemoveSource("Second", progress));
    REQUIRE(removed);
    SourceDetails replacement;
    replacement.Name = "Replacement";
    replacement.Type = "candidateType";
    replacement.Arg = "replacement";
    factory.OnPrepareAdd = [](SourceDetails& details) { details.Identifier = "SharedIdentity"; };
    REQUIRE(AddSource(replacement, progress));
}

TEST_CASE("RepoSources_AddRequiresResolvedIdentifier", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    SourceList sources;
    SourceDetailsInternal candidate;
    candidate.Name = "Candidate";
    candidate.Type = "Microsoft.PreIndexed.Package";
    candidate.Arg = "unused";
    candidate.Data = "PackageIdentity";
    candidate.Origin = SourceOrigin::User;
    REQUIRE_THROWS_HR(sources.AddSource(candidate), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_INVALID);
    REQUIRE(SourceList{}.GetSource(candidate.Name) == nullptr);
}

TEST_CASE("RepoSources_ConfigurableTestSourceExternalIdentity", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    auto type = AppInstaller::Repository::Microsoft::ConfigurableTestSourceFactory::Type();
    Source first{ "First", "{}", type, SourceTrustLevel::None, {} };
    Source second{ "Second", "{}", type, SourceTrustLevel::None, {} };
    ProgressCallback progress;
    REQUIRE(first.Add(progress));
    REQUIRE(second.Add(progress));

    Source firstReopened{ "First" };
    Source secondReopened{ "Second" };
    REQUIRE(CheckExternalSourceIdentifier(first.GetIdentifier()));
    REQUIRE(CheckExternalSourceIdentifier(second.GetIdentifier()));
    REQUIRE(first.GetIdentifier() != second.GetIdentifier());
    REQUIRE(firstReopened.GetIdentifier() == first.GetIdentifier());
    REQUIRE(secondReopened.GetIdentifier() == second.GetIdentifier());
}

TEST_CASE("RepoSources_IdentifierValidationTreatsDataAsOpaque", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    SetSetting(Stream::UserSources, "Sources:\n  - Name: Existing\n    Type: Microsoft.PreIndexed.Package\n"
        "    Arg: unused\n    Identifier: ExistingIdentity\n    Data: '{not-json'\n    IsTombstone: false\n");
    SourceList sources;
    SourceDetails candidate;
    candidate.Name = "Candidate";
    candidate.Type = "Microsoft.PreIndexed.Package";
    candidate.Arg = "unused";
    candidate.Identifier = "CandidateIdentity";
    candidate.Data = "{also-not-json";

    REQUIRE_NOTHROW(sources.ValidateSourceIdentity(candidate));
    candidate.Identifier = "ExistingIdentity";
    REQUIRE_THROWS_HR(sources.ValidateSourceIdentity(candidate), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
}

TEST_CASE("RepoSources_StaleRemovalPreservesReplacement", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    TestSourceFactory factory{ SourcesTestSource::Create };
    auto cleanup = wil::scope_exit([] { TestHook_ClearSourceFactoryOverrides(); });
    bool removed = false;
    factory.OnRemove = [&](const SourceDetails&) { removed = true; };
    TestHook_SetSourceFactoryOverride("candidateType", factory);
    SourceDetails details;
    details.Name = "Candidate";
    details.Type = "candidateType";
    details.Arg = "original";
    ProgressCallback progress;
    REQUIRE(AddSource(details, progress));
    Source stale{ details.Name };
    REQUIRE(RemoveSource(details.Name, progress));
    details.Arg = "replacement";
    REQUIRE(AddSource(details, progress));
    removed = false;

    REQUIRE_THROWS_HR(stale.Remove(progress), APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_CONFLICT);
    REQUIRE_FALSE(removed);
    REQUIRE(SourceList{}.GetSource(details.Name) != nullptr);
}

TEST_CASE("RepoSources_AddSource", "[sources]")
{
    SetSetting(Stream::UserSources, s_EmptySources);
    TestHook_ClearSourceFactoryOverrides();

    SourceDetails details;
    details.Name = "thisIsTheName";
    details.Type = "thisIsTheType";
    details.Arg = "thisIsTheArg";
    details.Data = "thisIsTheData";
    details.TrustLevel = Repository::SourceTrustLevel::None;
    details.Explicit = false;
    details.Priority = 42;

    bool addCalledOnFactory = false;
    TestSourceFactory factory{ SourcesTestSource::Create };
    factory.OnAdd = [&](SourceDetails& sd) { addCalledOnFactory = true; sd.Data = details.Data; };
    TestHook_SetSourceFactoryOverride(details.Type, factory);

    ProgressCallback progress;
    AddSource(details, progress);

    REQUIRE(addCalledOnFactory);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount + 1);

    REQUIRE(sources[0].Name == details.Name);
    REQUIRE(sources[0].Type == details.Type);
    REQUIRE(sources[0].Arg == details.Arg);
    REQUIRE(sources[0].Data == details.Data);
    REQUIRE(sources[0].LastUpdateTime != ConvertUnixEpochToSystemClock(0));
    REQUIRE(sources[0].Origin == SourceOrigin::User);
    REQUIRE(sources[0].TrustLevel == details.TrustLevel);
    REQUIRE(sources[0].Explicit == details.Explicit);
    REQUIRE(sources[0].Priority == details.Priority);

    RequireDefaultSourcesAt(sources, 1);
}

TEST_CASE("RepoSources_AddMultipleSources", "[sources]")
{
    SetSetting(Stream::UserSources, s_EmptySources);

    SourceDetails details;
    details.Name = "thisIsTheName";
    details.Type = "thisIsTheType";
    details.Arg = "thisIsTheArg";
    details.Data = "thisIsTheData";

    const char* suffix[2] = { "", "2" };

    TestSourceFactory factory1{ SourcesTestSource::Create };
    factory1.OnAdd = [&](SourceDetails& sd) { sd.Data = details.Data; };
    TestHook_SetSourceFactoryOverride(details.Type, factory1);

    ProgressCallback progress;
    AddSource(details, progress);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount + 1);

    REQUIRE(sources[0].Name == details.Name);
    REQUIRE(sources[0].Type == details.Type);
    REQUIRE(sources[0].Arg == details.Arg);
    REQUIRE(sources[0].Data == details.Data);
    REQUIRE(sources[0].LastUpdateTime != ConvertUnixEpochToSystemClock(0));
    REQUIRE(sources[0].Origin == SourceOrigin::User);

    RequireDefaultSourcesAt(sources, 1);

    SourceDetails details2;
    details2.Name = details.Name + suffix[1];
    details2.Type = details.Type + suffix[1];
    details2.Arg = details.Arg + suffix[1];
    details2.Data = details.Data + suffix[1];
    TestSourceFactory factory2{ SourcesTestSource::Create };
    factory2.OnAdd = [&](SourceDetails& sd) { sd.Data = details2.Data; };
    TestHook_SetSourceFactoryOverride(details2.Type, factory2);

    AddSource(details2, progress);

    sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount + 2);

    for (size_t i = 0; i < 2; ++i)
    {
        INFO("Source #" << i);
        REQUIRE(sources[i].Name == details.Name + suffix[i]);
        REQUIRE(sources[i].Type == details.Type + suffix[i]);
        REQUIRE(sources[i].Arg == details.Arg + suffix[i]);
        REQUIRE(sources[i].Data == details.Data + suffix[i]);
        REQUIRE(sources[i].LastUpdateTime != ConvertUnixEpochToSystemClock(0));
        REQUIRE(sources[i].Origin == SourceOrigin::User);
    }

    RequireDefaultSourcesAt(sources, 2);
}

TEST_CASE("RepoSources_UpdateSource", "[sources]")
{
    using namespace std::chrono_literals;

    SetSetting(Stream::UserSources, s_EmptySources);
    TestHook_ClearSourceFactoryOverrides();

    SourceDetails details;
    details.Name = "thisIsTheName";
    details.Type = "thisIsTheType";
    details.Arg = "thisIsTheArg";
    details.Data = "thisIsTheData";

    bool addCalledOnFactory = false;
    TestSourceFactory factory{ SourcesTestSource::Create };
    factory.OnAdd = [&](SourceDetails& sd) { addCalledOnFactory = true; sd.Data = details.Data; };
    TestHook_SetSourceFactoryOverride(details.Type, factory);

    ProgressCallback progress;
    AddSource(details, progress);

    REQUIRE(addCalledOnFactory);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount + 1);

    REQUIRE(sources[0].Name == details.Name);
    REQUIRE(sources[0].Type == details.Type);
    REQUIRE(sources[0].Arg == details.Arg);
    REQUIRE(sources[0].Data == details.Data);
    REQUIRE(sources[0].LastUpdateTime != ConvertUnixEpochToSystemClock(0));
    REQUIRE(sources[0].Origin == SourceOrigin::User);

    RequireDefaultSourcesAt(sources, 1);

    // Reset for a call to update
    bool updateCalledOnFactory = false;
    auto now = std::chrono::system_clock::now();
    factory.OnUpdate = [&](const SourceDetails&) { updateCalledOnFactory = true; };

    UpdateSource(details.Name, progress);

    REQUIRE(updateCalledOnFactory);

    sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount + 1);

    REQUIRE(sources[0].Name == details.Name);
    REQUIRE(sources[0].Type == details.Type);
    REQUIRE(sources[0].Arg == details.Arg);
    REQUIRE(sources[0].Data == details.Data);
    REQUIRE((now - sources[0].LastUpdateTime) < 1s);
}

TEST_CASE("RepoSources_UpdateSourceRetries", "[sources]")
{
    using namespace std::chrono_literals;

    SetSetting(Stream::UserSources, s_EmptySources);
    TestHook_ClearSourceFactoryOverrides();

    SourceDetails details;
    details.Name = "thisIsTheName";
    details.Type = "thisIsTheType";
    details.Arg = "thisIsTheArg";
    details.Data = "thisIsTheData";

    TestSourceFactory factory{ SourcesTestSource::Create };
    factory.OnAdd = [&](SourceDetails& sd) { sd.Data = details.Data; };
    TestHook_SetSourceFactoryOverride(details.Type, factory);

    ProgressCallback progress;
    AddSource(details, progress);

    // Reset for a call to update
    bool updateShouldThrow = false;
    bool updateCalledOnFactoryAgain = false;
    factory.OnUpdate = [&](const SourceDetails&)
    {
        if (updateShouldThrow)
        {
            updateShouldThrow = false;
            THROW_HR(E_ACCESSDENIED);
        }
        updateCalledOnFactoryAgain = true;
    };

    UpdateSource(details.Name, progress);

    REQUIRE(updateCalledOnFactoryAgain);
}

TEST_CASE("RepoSources_RemoveSource", "[sources]")
{
    SetSetting(Stream::UserSources, s_EmptySources);
    TestHook_ClearSourceFactoryOverrides();

    SourceDetails details;
    details.Name = "thisIsTheName";
    details.Type = "thisIsTheType";
    details.Arg = "thisIsTheArg";
    details.Data = "thisIsTheData";

    bool removeCalledOnFactory = false;
    TestSourceFactory factory{ SourcesTestSource::Create };
    factory.OnRemove = [&](const SourceDetails&) { removeCalledOnFactory = true; };
    TestHook_SetSourceFactoryOverride(details.Type, factory);

    ProgressCallback progress;
    AddSource(details, progress);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount + 1);

    RemoveSource(details.Name, progress);

    REQUIRE(removeCalledOnFactory);

    sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount);
}

TEST_CASE("RepoSources_RemoveDefaultSource", "[sources]")
{
    SetSetting(Stream::UserSources, s_EmptySources);
    TestHook_ClearSourceFactoryOverrides();

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount);
    REQUIRE(sources[0].Origin == SourceOrigin::Default);

    bool removeCalledOnFactory = false;
    TestSourceFactory factory{ SourcesTestSource::Create };
    factory.OnRemove = [&](const SourceDetails&) { removeCalledOnFactory = true; };
    TestHook_SetSourceFactoryOverride(sources[0].Type, factory);

    ProgressCallback progress;

    RemoveSource(sources[0].Name, progress);

    REQUIRE(removeCalledOnFactory);

    sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount - 1);
}

TEST_CASE("RepoSources_UpdateOnOpen", "[sources][SourceIdentity]")
{
    using namespace std::chrono_literals;

    TestHook_ClearSourceFactoryOverrides();

    std::string name = "testName";
    std::string type = "testType";
    std::string arg = "testArg";
    std::string data = "testData";

    bool updateCalledOnFactory = false;
    TestSourceFactory factory{ SourcesTestSource::Create };
    factory.OnUpdate = [&](const SourceDetails&) { updateCalledOnFactory = true; };
    factory.ShouldUpdateBeforeOpenResult = true;
    TestHook_SetSourceFactoryOverride(type, factory);

    SetSetting(Stream::UserSources, s_SingleSource);

    ProgressCallback progress;
    auto source = OpenSource(name, progress);

    REQUIRE(updateCalledOnFactory);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount + 1);

    REQUIRE(sources[0].Name == name);
    REQUIRE(sources[0].Type == type);
    REQUIRE(sources[0].Arg == arg);
    REQUIRE(sources[0].Data == data);
    REQUIRE(sources[0].LastUpdateTime != ConvertUnixEpochToSystemClock(0));
}

TEST_CASE("RepoSources_DropSourceByName", "[sources][SourceIdentity]")
{
    SetSetting(Stream::UserSources, s_ThreeSources);
    SetSetting(Stream::SourcesMetadata, s_ThreeSourcesMetadata);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == 3);

    DropSource("testName");

    sources = GetSources();
    REQUIRE(sources.size() == 2);

    const char* suffix[2] = { "2", "3" };

    for (size_t i = 0; i < 2; ++i)
    {
        INFO("Source #" << i);
        REQUIRE(sources[i].Name == "testName"s + suffix[i]);
        REQUIRE(sources[i].Type == "testType"s + suffix[i]);
        REQUIRE(sources[i].Arg == "testArg"s + suffix[i]);
        REQUIRE(sources[i].Data == "testData"s + suffix[i]);
        REQUIRE(sources[i].LastUpdateTime == ConvertUnixEpochToSystemClock(i + 1));
        REQUIRE(sources[i].Origin == SourceOrigin::User);
    }
}

TEST_CASE("RepoSources_DropMalformedLegacySource", "[sources][SourceIdentity]")
{
    SourceIdentityTestEnvironment environment;
    SetSetting(Stream::UserSources, "Sources:\n  - Name: Legacy\n    Type: Microsoft.PreIndexed.Package\n"
        "    Arg: unused\n    Data: '{broken'\n    IsTombstone: false\n");

    REQUIRE(Source::DropSource("Legacy"));
    REQUIRE(SourceList{}.GetSource("Legacy") == nullptr);
}

TEST_CASE("RepoSources_DropAllSources", "[sources][SourceIdentity]")
{
    SetSetting(Stream::UserSources, s_ThreeSources);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == 3);

    DropSource({});

    sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount);
    REQUIRE(sources[0].Origin == SourceOrigin::Default);
}


TEST_CASE("RepoSources_DropDefaultSourceByName", "[sources]")
{
    RemoveSetting(Stream::UserSources);
    SetSetting(Stream::SourcesMetadata, s_WingetDefaultMetadata);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount);

    // Verify the winget source has non-zero metadata before reset
    auto wingetBefore = std::find_if(sources.begin(), sources.end(), [](const SourceDetails& sd) { return sd.Name == "winget"; });
    REQUIRE(wingetBefore != sources.end());
    REQUIRE(wingetBefore->LastUpdateTime == ConvertUnixEpochToSystemClock(100));

    DropSource("winget");

    // Source should still be present as a Default source
    sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount);

    auto wingetAfter = std::find_if(sources.begin(), sources.end(), [](const SourceDetails& sd) { return sd.Name == "winget"; });
    REQUIRE(wingetAfter != sources.end());
    REQUIRE(wingetAfter->Origin == SourceOrigin::Default);
    // Metadata should be cleared
    REQUIRE(wingetAfter->LastUpdateTime == ConvertUnixEpochToSystemClock(0));
}

TEST_CASE("RepoSources_ResetTombstonedDefaultSourceByName", "[sources]")
{
    SetSetting(Stream::UserSources, s_WingetTombstoned);
    SetSetting(Stream::SourcesMetadata, s_WingetDefaultMetadata);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount - 1);

    auto wingetBefore = std::find_if(sources.begin(), sources.end(), [](const SourceDetails& sd) { return sd.Name == "winget"; });
    REQUIRE(wingetBefore == sources.end());

    DropSource("winget");

    sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount);

    auto wingetAfter = std::find_if(sources.begin(), sources.end(), [](const SourceDetails& sd) { return sd.Name == "winget"; });
    REQUIRE(wingetAfter != sources.end());
    REQUIRE(wingetAfter->Origin == SourceOrigin::Default);
    REQUIRE(wingetAfter->LastUpdateTime == ConvertUnixEpochToSystemClock(0));
}

TEST_CASE("RepoSources_DropDefaultSourceOverrideByName", "[sources]")
{
    SetSetting(Stream::UserSources, s_SingleSourceOverride);
    SetSetting(Stream::SourcesMetadata, s_WingetFontOverrideMetadata);

    std::vector<SourceDetails> sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount);

    // winget-font should be present as a User (override) source with metadata
    auto fontBefore = std::find_if(sources.begin(), sources.end(), [](const SourceDetails& sd) { return sd.Name == "winget-font"; });
    REQUIRE(fontBefore != sources.end());
    REQUIRE(fontBefore->Origin == SourceOrigin::User);
    REQUIRE(fontBefore->LastUpdateTime == ConvertUnixEpochToSystemClock(100));

    DropSource("winget-font");

    // winget-font should be restored to Default with cleared metadata
    sources = GetSources();
    REQUIRE(sources.size() == c_DefaultSourceCount);

    auto fontAfter = std::find_if(sources.begin(), sources.end(), [](const SourceDetails& sd) { return sd.Name == "winget-font"; });
    REQUIRE(fontAfter != sources.end());
    REQUIRE(fontAfter->Origin == SourceOrigin::Default);
    REQUIRE(fontAfter->LastUpdateTime == ConvertUnixEpochToSystemClock(0));
}

TEST_CASE("RepoSources_SearchAcrossMultipleSources", "[sources][SourceIdentity]")
{
    TestHook_ClearSourceFactoryOverrides();
    TestSourceFactory factory{ SourcesTestSource::Create };
    TestHook_SetSourceFactoryOverride("testType", factory);

    SetSetting(Stream::UserSources, s_TwoSource_AggregateSourceTest);

    ProgressCallback progress;
    auto source = OpenSource("", progress);

    SearchRequest request;
    auto result = source.Search(request);
    REQUIRE(result.Matches.size() == 6);
    REQUIRE_FALSE(result.Truncated);
    // matches are sorted in expected order
    REQUIRE((result.Matches[0].MatchCriteria.Type == MatchType::Exact && result.Matches[0].MatchCriteria.Field == PackageMatchField::Id));
    REQUIRE((result.Matches[1].MatchCriteria.Type == MatchType::Exact && result.Matches[1].MatchCriteria.Field == PackageMatchField::Id));
    REQUIRE((result.Matches[2].MatchCriteria.Type == MatchType::Exact && result.Matches[2].MatchCriteria.Field == PackageMatchField::Name));
    REQUIRE((result.Matches[3].MatchCriteria.Type == MatchType::Exact && result.Matches[3].MatchCriteria.Field == PackageMatchField::Name));
    REQUIRE((result.Matches[4].MatchCriteria.Type == MatchType::CaseInsensitive && result.Matches[4].MatchCriteria.Field == PackageMatchField::Id));
    REQUIRE((result.Matches[5].MatchCriteria.Type == MatchType::CaseInsensitive && result.Matches[5].MatchCriteria.Field == PackageMatchField::Id));

    // when truncate required
    request.MaximumResults = 3;
    result = source.Search(request);
    REQUIRE(result.Matches.size() == 3);
    REQUIRE(result.Truncated);
    // matches are sorted in expected order
    REQUIRE((result.Matches[0].MatchCriteria.Type == MatchType::Exact && result.Matches[0].MatchCriteria.Field == PackageMatchField::Id));
    REQUIRE((result.Matches[1].MatchCriteria.Type == MatchType::Exact && result.Matches[1].MatchCriteria.Field == PackageMatchField::Id));
    REQUIRE((result.Matches[2].MatchCriteria.Type == MatchType::Exact && result.Matches[2].MatchCriteria.Field == PackageMatchField::Name));
}

TEST_CASE("RepoSources_GroupPolicy_DefaultSource", "[sources][groupPolicy][SourceIdentity]")
{
    WHEN("Default source is disabled")
    {
        GroupPolicyTestOverride policies;
        policies.SetState(TogglePolicy::Policy::DefaultSource, PolicyState::Disabled);

        SECTION("Get source")
        {
            // Listing the sources should not return the default.
            SetSetting(Stream::UserSources, s_EmptySources);

            auto sources = GetSources();
            REQUIRE(sources.size() == c_DefaultSourceCount - 1);
        }
        SECTION("Add default source")
        {
            // We should not be able to add the default source manually.
            SetSetting(Stream::UserSources, s_EmptySources);

            ProgressCallback progress;
            SourceDetails details;
            details.Name = "winget";
            details.Type = "Microsoft.PreIndexed.Package";
            details.Arg = "https://cdn.winget.microsoft.com/cache";
            REQUIRE_POLICY_EXCEPTION(
                AddSource(details, progress),
                TogglePolicy::Policy::DefaultSource);
        }
        SECTION("Ignore default source from user")
        {
            // We should ignore any existing user source that is the same as the default.
            SetSetting(Stream::UserSources, s_DefaultSourceAsUserSource);

            auto sources = GetSources();
            REQUIRE(sources.size() == c_DefaultSourceCount - 1);
        }
        SECTION("Add same-name source from user")
        {
            // We should allow adding sources with the same name as the default but
            // pointing somewhere else.
            SetSetting(Stream::UserSources, s_EmptySources);
            TestHook_ClearSourceFactoryOverrides();

            SourceDetails details;
            details.Name = "winget";
            details.Type = "someType";
            details.Arg = "notWingetRealArg";
            details.Data = "someData";

            bool addCalledOnFactory = false;
            TestSourceFactory factory{ SourcesTestSource::Create };
            factory.OnAdd = [&](SourceDetails& sd) { addCalledOnFactory = true; sd.Data = details.Data; };
            TestHook_SetSourceFactoryOverride(details.Type, factory);

            ProgressCallback progress;
            AddSource(details, progress);

            REQUIRE(addCalledOnFactory);

            auto sources = GetSources();
            REQUIRE(sources.size() == c_DefaultSourceCount);

            REQUIRE(sources[0].Name == details.Name);
            REQUIRE(sources[0].Type == details.Type);
            REQUIRE(sources[0].Arg == details.Arg);
            REQUIRE(sources[0].Data == details.Data);
            REQUIRE(sources[0].Origin == SourceOrigin::User);
        }
        SECTION("Allow same name source from user")
        {
            // We should respect existing user sources with the same name.
            // We should allow adding sources with the same name as the default but
            // pointing somewhere else.
            SetSetting(Stream::UserSources, s_UserSourceNamedLikeDefault);

            auto sources = GetSources();
            REQUIRE(sources.size() == c_DefaultSourceCount);

            REQUIRE(sources[0].Name == "winget");
            REQUIRE(sources[0].Type == "testType");
            REQUIRE(sources[0].Arg == "testArg");
            REQUIRE(sources[0].Data == "testData");
            REQUIRE(sources[0].Origin == SourceOrigin::User);
        }
    }

    WHEN("Default source is enabled")
    {
        GroupPolicyTestOverride policies;
        policies.SetState(TogglePolicy::Policy::DefaultSource, PolicyState::Enabled);

        SECTION("Remove source is blocked")
        {
            // We should not be able to remove the default source.
            SetSetting(Stream::UserSources, s_EmptySources);

            ProgressCallback progress;
            REQUIRE_POLICY_EXCEPTION(
                RemoveSource("winget", progress),
                TogglePolicy::Policy::DefaultSource);
        }
        SECTION("Tombstone is overridden")
        {
            // We should ignore if the default source was already deleted.
            SetSetting(Stream::UserSources, s_DefaultSourcesTombstoned);

            auto sources = GetSources();
            REQUIRE(sources.size() == 1);
            REQUIRE(sources[0].Name == "winget");
            REQUIRE(sources[0].Origin == SourceOrigin::Default);
        }
        SECTION("Same name source is overridden")
        {
            // We should ignore existing user sources with the same name as the default.
            SetSetting(Stream::UserSources, s_UserSourceNamedLikeDefault);

            auto sources = GetSources();
            REQUIRE(sources.size() == c_DefaultSourceCount);

            REQUIRE(sources[1].Name == "winget");
            REQUIRE(sources[1].Arg == "https://cdn.winget.microsoft.com/cache");
            REQUIRE(sources[1].Origin == SourceOrigin::Default);
        }
    }
}

TEST_CASE("RepoSources_GroupPolicy_AdditionalSources", "[sources][groupPolicy][SourceIdentity]")
{
    WHEN("Additional sources are enabled")
    {
        GroupPolicyTestOverride policies;
        policies.SetState(TogglePolicy::Policy::AdditionalSources, PolicyState::Enabled);

        SECTION("Additional sources are listed")
        {
            // Getting the current sources should list the additional sources.
            std::vector<SourceFromPolicy> policySources;
            const std::string suffix[3] = { "", "2", "3" };
            for (size_t i = 0; i < 3; ++i)
            {
                SourceFromPolicy source;
                source.Name = "name" + suffix[i];
                source.Type = "type" + suffix[i];
                source.Arg = "arg" + suffix[i];
                source.Data = "data" + suffix[i];
                source.Identifier = "id" + suffix[i];
                source.TrustLevel = { "Trusted" };
                source.Explicit = (i % 2 == 0);

                // Leave the first source without a priority to verify the default value.
                if (i != 0)
                {
                    source.Priority = static_cast<int32_t>(i);
                }

                policySources.emplace_back(std::move(source));
            }

            policies.SetValue<ValuePolicy::AdditionalSources>(policySources);
            SetSetting(Stream::UserSources, s_EmptySources);

            auto sources = GetSources();

            // Compare in descending priority order.
            std::reverse(policySources.begin(), policySources.end());

            // The source list includes the default source
            REQUIRE(sources.size() == policySources.size() + c_DefaultSourceCount);
            REQUIRE(sources.back().Origin == SourceOrigin::Default);

            for (size_t i = 0; i < policySources.size(); ++i)
            {
                INFO("Source #" << i);
                REQUIRE(sources[i].Name == policySources[i].Name);
                REQUIRE(sources[i].Type == policySources[i].Type);
                REQUIRE(sources[i].Arg == policySources[i].Arg);
                REQUIRE(sources[i].Data == policySources[i].Data);
                REQUIRE(sources[i].Identifier == policySources[i].Identifier);
                REQUIRE(sources[i].Origin == SourceOrigin::GroupPolicy);
                REQUIRE(sources[i].Explicit == policySources[i].Explicit);
                REQUIRE(WI_IsFlagSet(sources[i].TrustLevel, SourceTrustLevel::Trusted));
                REQUIRE(sources[i].Priority == policySources[i].Priority.value_or(0));
            }
        }
        SECTION("Priority sorts additional sources")
        {
            policies.SetState(TogglePolicy::Policy::ExperimentalFeatures, PolicyState::Disabled);

            // The sources are given in increasing priority order; the result should be the reverse.
            std::vector<SourceFromPolicy> policySources;
            const std::string suffix[3] = { "", "2", "3" };
            for (size_t i = 0; i < 3; ++i)
            {
                SourceFromPolicy source;
                source.Name = "name" + suffix[i];
                source.Type = "type" + suffix[i];
                source.Arg = "arg" + suffix[i];
                source.Data = "data" + suffix[i];
                source.Identifier = "id" + suffix[i];
                source.Priority = static_cast<int32_t>(i) + 1;
                policySources.emplace_back(std::move(source));
            }

            policies.SetValue<ValuePolicy::AdditionalSources>(policySources);
            SetSetting(Stream::UserSources, s_EmptySources);

            auto sources = GetSources();

            REQUIRE(sources.size() == policySources.size() + c_DefaultSourceCount);

            for (size_t i = 0; i < policySources.size(); ++i)
            {
                size_t policyIndex = policySources.size() - 1 - i;
                INFO("Source #" << i << " [" << policyIndex << "]");
                REQUIRE(sources[i].Name == policySources[policyIndex].Name);
                REQUIRE(sources[i].Origin == SourceOrigin::GroupPolicy);
                REQUIRE(sources[i].Priority == policySources[policyIndex].Priority.value());
            }

            // The default sources have a priority of 0, so they come after all of the policy sources.
            for (size_t i = policySources.size(); i < sources.size(); ++i)
            {
                INFO("Source #" << i);
                REQUIRE(sources[i].Origin == SourceOrigin::Default);
                REQUIRE(sources[i].Priority == 0);
            }
        }
        SECTION("Same-name user source is overridden")
        {
            // User sources with the same name as an additional source are ignored.
            SourceFromPolicy policySource;
            policySource.Name = "testName";
            policySource.Type = "notTestType";
            policySource.Arg = "notTestArg";
            policySource.Data = "notTestData";
            policySource.Identifier = "notTestId";

            policies.SetValue<ValuePolicy::AdditionalSources>({ policySource });
            SetSetting(Stream::UserSources, s_SingleSource);

            auto sources = GetSources();

            // The source list includes the default source
            REQUIRE(sources.size() == c_DefaultSourceCount + 1);
            REQUIRE(sources[1].Origin == SourceOrigin::Default);

            REQUIRE(sources[0].Name == policySource.Name);
            REQUIRE(sources[0].Type == policySource.Type);
            REQUIRE(sources[0].Arg == policySource.Arg);
            REQUIRE(sources[0].Data == policySource.Data);
            REQUIRE(sources[0].Identifier == policySource.Identifier);
            REQUIRE(sources[0].Origin == SourceOrigin::GroupPolicy);
        }
        SECTION("Cannot remove additional source")
        {
            // An additional source cannot be removed.
            SourceFromPolicy policySource;
            policySource.Name = "name";
            policySource.Type = "type";
            policySource.Arg = "arg";
            policySource.Data = "data";
            policySource.Identifier = "id";

            bool removeCalledOnFactory = false;
            TestSourceFactory factory{ SourcesTestSource::Create };
            factory.OnRemove = [&](const SourceDetails&) { removeCalledOnFactory = true; };
            TestHook_SetSourceFactoryOverride(policySource.Type, factory);

            policies.SetValue<ValuePolicy::AdditionalSources>({ policySource });
            SetSetting(Stream::UserSources, s_EmptySources);

            ProgressCallback progress;
            REQUIRE_POLICY_EXCEPTION(
                RemoveSource(policySource.Name, progress),
                TogglePolicy::Policy::AdditionalSources);
            REQUIRE_FALSE(removeCalledOnFactory);
        }
        SECTION("Additional source overrides default")
        {
            // An additional source with the same name as a default overrides it.
            SourceFromPolicy policySource;
            policySource.Name = "winget";
            policySource.Type = "notDefaultType";
            policySource.Arg = "notDefaultArg";
            policySource.Data = "notDefaultData";
            policySource.Identifier = "notDefaultId";

            policies.SetValue<ValuePolicy::AdditionalSources>({ policySource });
            SetSetting(Stream::UserSources, s_EmptySources);

            auto sources = GetSources();

            REQUIRE(sources.size() == c_DefaultSourceCount);
            REQUIRE(sources[0].Name == policySource.Name);
            REQUIRE(sources[0].Type == policySource.Type);
            REQUIRE(sources[0].Arg == policySource.Arg);
            REQUIRE(sources[0].Data == policySource.Data);
            REQUIRE(sources[0].Identifier == policySource.Identifier);
            REQUIRE(sources[0].Origin == SourceOrigin::GroupPolicy);
        }
    }
}

TEST_CASE("RepoSources_GroupPolicy_AllowedSources", "[sources][groupPolicy][SourceIdentity]")
{
    WHEN("Allowed sources are enabled")
    {
        GroupPolicyTestOverride policies;
        policies.SetState(TogglePolicy::Policy::AllowedSources, PolicyState::Enabled);

        SECTION("Add allowed source")
        {
            // We should be able to add sources in the allow list.
            SourceFromPolicy policySource;
            policySource.Name = "testName";
            policySource.Type = "testType";
            policySource.Arg = "testArg";
            policySource.Data = "testData";
            policySource.Identifier = "testId";

            policies.SetValue<ValuePolicy::AllowedSources>({ policySource });
            SetSetting(Stream::UserSources, s_EmptySources);
            TestHook_ClearSourceFactoryOverrides();

            bool addCalledOnFactory = false;
            TestSourceFactory factory{ SourcesTestSource::Create };
            factory.OnPrepareAdd = [&](SourceDetails& sd) { sd.Identifier = policySource.Identifier; };
            factory.OnAdd = [&](SourceDetails& sd)
            {
                addCalledOnFactory = true;
                sd.Data = policySource.Data;
            };
            TestHook_SetSourceFactoryOverride(policySource.Type, factory);

            ProgressCallback progress;
            SourceDetails details;
            details.Name = policySource.Name;
            details.Type = policySource.Type;
            details.Arg = policySource.Arg;
            AddSource(details, progress);

            REQUIRE(addCalledOnFactory);

            // The source list includes the default source
            auto sources = GetSources();
            REQUIRE(sources.size() == c_DefaultSourceCount + 1);
            REQUIRE(sources[1].Origin == SourceOrigin::Default);

            REQUIRE(sources[0].Name == policySource.Name);
            REQUIRE(sources[0].Type == policySource.Type);
            REQUIRE(sources[0].Arg == policySource.Arg);
            REQUIRE(sources[0].Data == policySource.Data);
            REQUIRE(sources[0].Identifier == policySource.Identifier);
            REQUIRE(sources[0].Origin == SourceOrigin::User);
        }
        SECTION("Cannot add non-allowed source")
        {
            // We should not be allowed to add anything not matching the allow list.
            SourceFromPolicy policySource;
            policySource.Name = "testName";
            policySource.Type = "testType";
            policySource.Arg = "testArg";
            policySource.Data = "testData";
            policySource.Identifier = "testId";

            policies.SetValue<ValuePolicy::AllowedSources>({ policySource });
            SetSetting(Stream::UserSources, s_EmptySources);

            ProgressCallback progress;
            SourceDetails details;
            details.Name = "notAllowed";
            details.Type = "type";
            details.Arg = "arg";

            bool addCalledOnFactory = false;
            TestSourceFactory factory{ SourcesTestSource::Create };
            factory.OnAdd = [&](SourceDetails&) { addCalledOnFactory = true; };
            TestHook_SetSourceFactoryOverride(details.Type, factory);

            REQUIRE_POLICY_EXCEPTION(
                AddSource(details, progress),
                TogglePolicy::Policy::AllowedSources);
            REQUIRE_FALSE(addCalledOnFactory);
        }
    }

    WHEN("Allowed sources are disabled")
    {
        GroupPolicyTestOverride policies;
        policies.SetState(TogglePolicy::Policy::AllowedSources, PolicyState::Disabled);

        SECTION("Cannot add any source")
        {
            SetSetting(Stream::UserSources, s_EmptySources);

            ProgressCallback progress;
            SourceDetails details;
            details.Name = "name";
            details.Type = "type";
            details.Arg = "arg";

            bool addCalledOnFactory = false;
            TestSourceFactory factory{ SourcesTestSource::Create };
            factory.OnAdd = [&](SourceDetails&) { addCalledOnFactory = true; };
            TestHook_SetSourceFactoryOverride(details.Type, factory);

            REQUIRE_POLICY_EXCEPTION(
                AddSource(details, progress),
                TogglePolicy::Policy::AllowedSources);
            REQUIRE_FALSE(addCalledOnFactory);

            auto sources = GetSources();
            REQUIRE(sources.size() == c_DefaultSourceCount);
            REQUIRE(sources[0].Origin == SourceOrigin::Default);
        }
        SECTION("Existing sources are ignored")
        {
            SetSetting(Stream::UserSources, s_SingleSource);

            auto sources = GetSources();
            REQUIRE(sources.size() == c_DefaultSourceCount);
            REQUIRE(sources[0].Origin == SourceOrigin::Default);
        }
    }
}

TEST_CASE("RepoSources_OpenMultipleWithSingleFailure", "[sources][SourceIdentity]")
{
    TestHook_ClearSourceFactoryOverrides();
    TestSourceFactory factory{ FailingSourcesTestSource::CreateFailWinget };
    TestHook_SetSourceFactoryOverride("testType", factory);

    SetSetting(Stream::UserSources, s_TwoSource_AggregateSourceTest);

    ProgressCallback progress;
    auto result = OpenSource("", progress);

    REQUIRE(result);

    SearchResult searchResult = result.Search({});

    REQUIRE(searchResult.Failures.size() == 1);

    HRESULT openFailure = S_OK;
    try
    {
        std::rethrow_exception(searchResult.Failures[0].Exception);
    }
    catch (const wil::ResultException& re)
    {
        openFailure = re.GetErrorCode();
    }
    catch (...) {}

    REQUIRE(openFailure == FailingSourcesTestSource::FailingHR);
}

TEST_CASE("RepoSources_OpenMultipleWithTotalFailure", "[sources][SourceIdentity]")
{
    TestHook_ClearSourceFactoryOverrides();
    TestSourceFactory factory{ FailingSourcesTestSource::CreateFailAll };
    TestHook_SetSourceFactoryOverride("testType", factory);

    SetSetting(Stream::UserSources, s_TwoSource_AggregateSourceTest);

    ProgressCallback progress;
    REQUIRE_THROWS_HR(OpenSource("", progress), APPINSTALLER_CLI_ERROR_FAILED_TO_OPEN_ALL_SOURCES);
}

TEST_CASE("RepoSources_UpdateSettingsDuringAction_SourcesUpdate", "[sources][SourceIdentity]")
{
    SetSetting(Stream::UserSources, s_SingleSource);
    SetSetting(Stream::SourcesMetadata, s_SingleSourceMetadata);

    std::string userSourcesUpdate{ s_DoubleSource };
    std::string sourcesMetadataUpdate{ s_DoubleSourceMetadata };

    std::string singleSourceName = "testName";
    std::string doubleSourceName = "testName2";

    std::string unusedSourceName = "unusedName";
    std::string unusedSourceArg = "unusedArg";
    std::string testSourceType = "testType";

    TestHook_ClearSourceFactoryOverrides();
    TestSourceFactory factory{ FailingSourcesTestSource::CreateFailAll };
    auto settingsUpdate = [&](const AppInstaller::Repository::SourceDetails&) 
    {
        SetSetting(Stream::UserSources, userSourcesUpdate);
        SetSetting(Stream::SourcesMetadata, sourcesMetadataUpdate);
    };
    factory.OnAdd = settingsUpdate;
    factory.OnUpdate = settingsUpdate;
    factory.OnRemove = settingsUpdate;
    TestHook_SetSourceFactoryOverride(testSourceType, factory);

    ProgressCallback progress;

    SECTION("Add")
    {
        SourceDetails addedSource;
        addedSource.Name = unusedSourceName;
        addedSource.Type = testSourceType;
        addedSource.Arg = unusedSourceArg;
        AddSource(addedSource, progress);

        auto sources = GetSources();
        REQUIRE(sources.size() == 3 + c_DefaultSourceCount);

        REQUIRE(sources[0].Name == singleSourceName);
        REQUIRE(sources[1].Name == doubleSourceName);
        REQUIRE(sources[2].Name == addedSource.Name);
    }
    SECTION("Add conflicting")
    {
        SourceDetails addedSource;
        addedSource.Name = doubleSourceName;
        addedSource.Type = testSourceType;
        addedSource.Arg = unusedSourceArg;
        REQUIRE_THROWS_HR(AddSource(addedSource, progress), APPINSTALLER_CLI_ERROR_SOURCE_NAME_ALREADY_EXISTS);
    }
    SECTION("Update")
    {
        UpdateSource(singleSourceName, progress);

        auto sources = GetSources();
        REQUIRE(sources.size() == 2 + c_DefaultSourceCount);

        REQUIRE(sources[0].Name == singleSourceName);
        REQUIRE(sources[1].Name == doubleSourceName);
    }
    SECTION("Remove")
    {
        RemoveSource(singleSourceName, progress);

        auto sources = GetSources();
        REQUIRE(sources.size() == 1 + c_DefaultSourceCount);

        REQUIRE(sources[0].Name == doubleSourceName);
    }
    SECTION("Remove already removed")
    {
        userSourcesUpdate = s_EmptySources;
        sourcesMetadataUpdate = s_EmptySources;

        RemoveSource(singleSourceName, progress);

        auto sources = GetSources();
        REQUIRE(sources.size() == c_DefaultSourceCount);
    }
}

TEST_CASE("RepoSources_UpdateSettingsDuringAction_MetadataUpdate", "[sources][SourceIdentity]")
{
    SetSetting(Stream::UserSources, s_SingleSource);
    SetSetting(Stream::SourcesMetadata, s_SingleSourceMetadata);

    std::string sourcesMetadataUpdate{ s_SingleSourceMetadataUpdate };
    int64_t updateTime = 101;

    std::string singleSourceName = "testName";
    std::string doubleSourceName = "testName2";

    std::string unusedSourceName = "unusedName";
    std::string unusedSourceArg = "unusedArg";
    std::string testSourceType = "testType";

    TestHook_ClearSourceFactoryOverrides();
    TestSourceFactory factory{ FailingSourcesTestSource::CreateFailAll };
    auto settingsUpdate = [&](const AppInstaller::Repository::SourceDetails&)
    {
        SetSetting(Stream::SourcesMetadata, sourcesMetadataUpdate);
    };
    factory.OnAdd = settingsUpdate;
    factory.OnUpdate = settingsUpdate;
    factory.OnRemove = settingsUpdate;
    TestHook_SetSourceFactoryOverride(testSourceType, factory);

    ProgressCallback progress;

    SECTION("Add")
    {
        SourceDetails addedSource;
        addedSource.Name = unusedSourceName;
        addedSource.Type = testSourceType;
        addedSource.Arg = unusedSourceArg;
        AddSource(addedSource, progress);

        auto sources = GetSources();
        REQUIRE(sources.size() == 2 + c_DefaultSourceCount);

        REQUIRE(sources[0].Name == singleSourceName);
        REQUIRE(ConvertSystemClockToUnixEpoch(sources[0].LastUpdateTime) == updateTime);
        REQUIRE(sources[1].Name == addedSource.Name);
    }
    SECTION("Update")
    {
        UpdateSource(singleSourceName, progress);

        auto sources = GetSources();
        REQUIRE(sources.size() == 1 + c_DefaultSourceCount);

        REQUIRE(sources[0].Name == singleSourceName);
        REQUIRE(ConvertSystemClockToUnixEpoch(sources[0].LastUpdateTime) > updateTime);
    }
    SECTION("Remove")
    {
        RemoveSource(singleSourceName, progress);

        auto sources = GetSources();
        REQUIRE(sources.size() == c_DefaultSourceCount);
    }
}

TEST_CASE("RepoSources_RestoringWellKnownSource", "[sources][SourceIdentity]")
{
    TestHook_ClearSourceFactoryOverrides();
    RemoveSetting(Stream::UserSources);

    Source storeSource{ WellKnownSource::MicrosoftStore };
    SourceDetails details = storeSource.GetDetails();
    REQUIRE(!details.CertificatePinningConfiguration.IsEmpty());

    TestSourceFactory factory{ SourcesTestSource::Create };
    TestHook_SetSourceFactoryOverride(details.Type, factory);

    ProgressCallback progress;

    REQUIRE(storeSource.Remove(progress));

    Source storeAfterRemove{ details.Name };
    REQUIRE(!storeAfterRemove);

    SECTION("with well known name")
    {
        Source addStoreBack{ details.Name, details.Arg, details.Type, Repository::SourceTrustLevel::None, {} };
        REQUIRE(addStoreBack.Add(progress));

        Source storeAfterAdd{ details.Name };
        REQUIRE(storeAfterAdd);
        REQUIRE(!storeAfterAdd.GetDetails().CertificatePinningConfiguration.IsEmpty());
    }

    SECTION("with different name")
    {
        std::string newName = details.Name + "_new";
        Source addStoreBack{ newName, details.Arg, details.Type, Repository::SourceTrustLevel::None, {} };
        REQUIRE(addStoreBack.Add(progress));

        Source storeAfterAdd{ newName };
        REQUIRE(storeAfterAdd);
        REQUIRE(storeAfterAdd.GetDetails().CertificatePinningConfiguration.IsEmpty());
    }
}

TEST_CASE("RepoSources_GroupPolicy_BypassCertificatePinningForMicrosoftStore", "[sources][groupPolicy]")
{
    TestHook_ClearSourceFactoryOverrides();

    SECTION("Not configured")
    {
        GroupPolicyTestOverride policies;
        policies.SetState(TogglePolicy::Policy::BypassCertificatePinningForMicrosoftStore, PolicyState::NotConfigured);
        Source source(WellKnownSource::MicrosoftStore);
        REQUIRE_FALSE(source.GetDetails().CertificatePinningConfiguration.IsEmpty());
    }

    SECTION("Enabled")
    {
        GroupPolicyTestOverride policies;
        policies.SetState(TogglePolicy::Policy::BypassCertificatePinningForMicrosoftStore, PolicyState::Enabled);
        Source source(WellKnownSource::MicrosoftStore);
        REQUIRE(source.GetDetails().CertificatePinningConfiguration.IsEmpty());
    }

    SECTION("Disabled")
    {
        GroupPolicyTestOverride policies;
        policies.SetState(TogglePolicy::Policy::BypassCertificatePinningForMicrosoftStore, PolicyState::Disabled);
        Source source(WellKnownSource::MicrosoftStore);
        REQUIRE_FALSE(source.GetDetails().CertificatePinningConfiguration.IsEmpty());
    }
}

TEST_CASE("RepoSources_BuiltInDesktopFrameworkSourceAlwaysCreatable", "[sources]")
{
    Source source(WellKnownSource::DesktopFrameworks);
    REQUIRE(source);
}

TEST_CASE("RepoSources_MicrosoftStore_CertificatePinningLifetimeCheck", "[sources]")
{
    TestHook_ClearSourceFactoryOverrides();

    GroupPolicyTestOverride policies;
    policies.SetState(TogglePolicy::Policy::BypassCertificatePinningForMicrosoftStore, PolicyState::Disabled);
    Source source(WellKnownSource::MicrosoftStore);
    REQUIRE_FALSE(source.GetDetails().CertificatePinningConfiguration.IsEmpty());

    // The configuration's remaining lifetime is the *maximum* of the remaining lifetimes of the individual chains.
    // A chain's remaining lifetime is the *minimum* of the remaining lifetimes of the individual certificates.
    // A certificate's remaining lifetime is a value between 0.0 and 1.0 that is the ratio of remaining valid time to total valid time.

    // The goal of this test is to warn when the pinning configuration may be in danger of expiration; either via certificate validity or
    // more likely by renewals causing the pinning to reject the new, correct certificates. It operates in percentage lifetime to normalize
    // the values across the chain.
    INFO("If this test has failed, the pinning certificates may be nearing expiration and should be investigated.");
    double lifetimePercentage = source.GetDetails().CertificatePinningConfiguration.GetRemainingLifetimePercentage();
    REQUIRE(lifetimePercentage > 0.25);
}
