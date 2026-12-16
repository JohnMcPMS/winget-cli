// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#include "pch.h"
#include "WorkflowCommon.h"
#include "TestHooks.h"
#include "TestSettings.h"
#include <Commands/PinCommand.h>
#include <Workflows/PinFlow.h>
#include <Microsoft/PinningIndex.h>
#include <AppInstallerFileLogger.h>
#include <AppInstallerRuntime.h>
#include <AppInstallerVersions.h>
#include <winget/PinningData.h>

using namespace TestCommon;
using namespace AppInstaller::CLI;
using namespace AppInstaller::CLI::Workflow;
using namespace AppInstaller::Repository::Microsoft;
using namespace AppInstaller::Utility;
using namespace AppInstaller::Pinning;
using namespace AppInstaller::SQLite;

TEST_CASE("PinFlow_Add", "[PinFlow][workflow]")
{
    TempFile indexFile("pinningIndex", ".db");
    TestHook::SetPinningIndex_Override pinningIndexOverride(indexFile.GetPath());

    std::ostringstream pinAddOutput;
    TestContext addContext{ pinAddOutput, std::cin };
    OverrideForCompositeInstalledSource(addContext, CreateTestSource({ TSR::TestInstaller_Exe }));
    addContext.Args.AddArg(Execution::Args::Type::Query, TSR::TestInstaller_Exe.Query);
    addContext.Args.AddArg(Execution::Args::Type::BlockingPin);

    PinAddCommand pinAdd({});
    pinAdd.Execute(addContext);
    INFO(pinAddOutput.str());

    SECTION("Pin is saved")
    {
        auto index = PinningIndex::Open(indexFile.GetPath().u8string(), SQLiteStorageBase::OpenDisposition::Read);
        auto pins = index.GetAllPins();
        REQUIRE(pins.size() == 1);
        REQUIRE(pins[0].GetType() == PinType::Blocking);
        REQUIRE(pins[0].GetGatedVersion().ToString() == "");
        REQUIRE(pins[0].GetKey().PackageId == "AppInstallerCliTest.TestExeInstaller");
        REQUIRE(pins[0].GetKey().SourceId == "*TestSource");

        std::ostringstream pinListOutput;
        TestContext listContext{ pinListOutput, std::cin };
        OverrideForCompositeInstalledSource(listContext, CreateTestSource({ TSR::TestInstaller_Exe }));
        listContext.Args.AddArg(Execution::Args::Type::Query, TSR::TestInstaller_Exe.Query);

        PinListCommand pinList({});
        pinList.Execute(listContext);

        INFO(pinListOutput.str());
        REQUIRE(pinListOutput.str().find("AppInstallerCliTest.TestExeInstaller"));
        REQUIRE(pinListOutput.str().find("Blocking"));
    }
    SECTION("Remove pin")
    {
        std::ostringstream pinRemoveOutput;
        TestContext removeContext{ pinRemoveOutput, std::cin };
        OverrideForCompositeInstalledSource(removeContext, CreateTestSource({ TSR::TestInstaller_Exe }));
        removeContext.Args.AddArg(Execution::Args::Type::Query, TSR::TestInstaller_Exe.Query);

        PinRemoveCommand pinRemove({});
        pinRemove.Execute(removeContext);
        INFO(pinRemoveOutput.str());

        auto index = PinningIndex::Open(indexFile.GetPath().u8string(), SQLiteStorageBase::OpenDisposition::Read);
        auto pins = index.GetAllPins();
        REQUIRE(pins.empty());
    }
    SECTION("Reset pins")
    {
        std::ostringstream pinResetOutput;
        TestContext resetContext{ pinResetOutput, std::cin };

        SECTION("Without --force")
        {
            OverrideForCompositeInstalledSource(resetContext, CreateTestSource({ TSR::TestInstaller_Exe }));
            PinResetCommand pinReset({});
            pinReset.Execute(resetContext);
            INFO(pinResetOutput.str());

            auto index = PinningIndex::Open(indexFile.GetPath().u8string(), SQLiteStorageBase::OpenDisposition::Read);
            auto pins = index.GetAllPins();
            REQUIRE(pins.size() == 1);
        }
        SECTION("With --force")
        {
            resetContext.Args.AddArg(Execution::Args::Type::Force);

            PinResetCommand pinReset({});
            pinReset.Execute(resetContext);
            INFO(pinResetOutput.str());

            auto index = PinningIndex::Open(indexFile.GetPath().u8string(), SQLiteStorageBase::OpenDisposition::Read);
            auto pins = index.GetAllPins();
            REQUIRE(pins.empty());
        }
    }
    SECTION("Update pin")
    {
        std::ostringstream pinUpdateOutput;
        TestContext updateContext{ pinUpdateOutput, std::cin };
        OverrideForCompositeInstalledSource(updateContext, CreateTestSource({ TSR::TestInstaller_Exe }));
        updateContext.Args.AddArg(Execution::Args::Type::Query, TSR::TestInstaller_Exe.Query);

        SECTION("Without --force")
        {
            PinAddCommand pinUpdate({});
            pinUpdate.Execute(updateContext);
            INFO(pinUpdateOutput.str());
            REQUIRE_TERMINATED_WITH(updateContext, APPINSTALLER_CLI_ERROR_PIN_ALREADY_EXISTS);

            auto index = PinningIndex::Open(indexFile.GetPath().u8string(), SQLiteStorageBase::OpenDisposition::Read);
            auto pins = index.GetAllPins();
            REQUIRE(pins.size() == 1);
            REQUIRE(pins[0].GetType() == PinType::Blocking);
        }
        SECTION("With --force")
        {
            updateContext.Args.AddArg(Execution::Args::Type::Force);

            PinAddCommand pinUpdate({});
            pinUpdate.Execute(updateContext);
            INFO(pinUpdateOutput.str());

            auto index = PinningIndex::Open(indexFile.GetPath().u8string(), SQLiteStorageBase::OpenDisposition::Read);
            auto pins = index.GetAllPins();
            REQUIRE(pins.size() == 1);
            REQUIRE(pins[0].GetType() == PinType::Pinning);
        }
    }
}

TEST_CASE("PinFlow_Add_NotFound", "[PinFlow][workflow]")
{
    TempFile indexFile("pinningIndex", ".db");
    TestHook::SetPinningIndex_Override pinningIndexOverride(indexFile.GetPath());

    std::ostringstream pinAddOutput;
    TestContext addContext{ pinAddOutput, std::cin };
    OverrideForCompositeInstalledSource(addContext, CreateTestSource({}));
    addContext.Args.AddArg(Execution::Args::Type::Query, "This package doesn't exist"sv);

    PinAddCommand pinAdd({});
    pinAdd.Execute(addContext);
    INFO(pinAddOutput.str());

    REQUIRE_TERMINATED_WITH(addContext, APPINSTALLER_CLI_ERROR_NO_APPLICATIONS_FOUND);
}

TEST_CASE("PinFlow_ListEmpty", "[PinFlow][workflow]")
{
    TempFile indexFile("pinningIndex", ".db");
    TestHook::SetPinningIndex_Override pinningIndexOverride(indexFile.GetPath());

    std::ostringstream pinListOutput;
    TestContext listContext{ pinListOutput, std::cin };
    OverrideForCompositeInstalledSource(listContext, CreateTestSource({}));

    PinListCommand pinList({});
    pinList.Execute(listContext);
    INFO(pinListOutput.str());

     REQUIRE(pinListOutput.str().find(Resource::LocString(Resource::String::PinNoPinsExist)) != std::string::npos);
}

TEST_CASE("PinFlow_RemoveNonExisting", "[PinFlow][workflow]")
{
    TempFile indexFile("pinningIndex", ".db");
    TestHook::SetPinningIndex_Override pinningIndexOverride(indexFile.GetPath());

    std::ostringstream pinRemoveOutput;
    TestContext removeContext{ pinRemoveOutput, std::cin };
    OverrideForCompositeInstalledSource(removeContext, CreateTestSource({ TSR::TestInstaller_Exe }));
    removeContext.Args.AddArg(Execution::Args::Type::Query, TSR::TestInstaller_Exe.Query);

    PinRemoveCommand pinRemove({});
    pinRemove.Execute(removeContext);
    INFO(pinRemoveOutput.str());

    REQUIRE_TERMINATED_WITH(removeContext, APPINSTALLER_CLI_ERROR_PIN_DOES_NOT_EXIST);
}

TEST_CASE("PinFlow_ResetEmpty", "[PinFlow][workflow]")
{
    TempFile indexFile("pinningIndex", ".db");
    TestHook::SetPinningIndex_Override pinningIndexOverride(indexFile.GetPath());

    std::ostringstream pinResetOutput;
    TestContext resetContext{ pinResetOutput, std::cin };
    resetContext.Args.AddArg(Execution::Args::Type::Force);

    PinResetCommand pinReset({});
    pinReset.Execute(resetContext);
    INFO(pinResetOutput.str());

    REQUIRE(pinResetOutput.str().find(Resource::LocString(Resource::String::PinNoPinsExist)) != std::string::npos);
}

TEST_CASE("PinFlow_ResetWithSource", "[PinFlow][workflow][SourceIdentity]")
{
    GroupPolicyTestOverride policies;
    TempFile indexFile("pinningIndex", ".db");
    TempFile logFile{ "PinResetSourceValidation", ".log" };
    TestHook::SetPinningIndex_Override pinningIndexOverride(indexFile.GetPath());

    Pin sourcePin = Pin::CreateBlockingPin({ "package", "sourceId" });
    Pin otherSourcePin = Pin::CreatePinningPin({ "package", "otherSourceId" });
    Pin installedPin = Pin::CreateBlockingPin(PinKey::GetPinKeyForInstalled("productCode"));
    {
        auto index = PinningIndex::CreateNew(indexFile.GetPath().u8string());
        index.AddPin(sourcePin);
        index.AddPin(otherSourcePin);
        index.AddPin(installedPin);
    }

    std::string sourceName = "TestSource";
    std::string requestedSourceName = sourceName;
    std::string sourceIdentifier = "sourceId";
    bool includeIdentifier = true;
    bool scopedReset = true;
    HRESULT expectedResult = S_OK;

    SECTION("Known source")
    {
    }
    SECTION("Unknown source")
    {
        requestedSourceName = "MissingSource";
        expectedResult = APPINSTALLER_CLI_ERROR_SOURCE_NAME_DOES_NOT_EXIST;
    }
    SECTION("Empty source identifier")
    {
        sourceIdentifier.clear();
        expectedResult = APPINSTALLER_CLI_ERROR_SOURCE_DATA_MISSING;
    }
    SECTION("Missing source identifier")
    {
        includeIdentifier = false;
        expectedResult = APPINSTALLER_CLI_ERROR_SOURCE_DATA_MISSING;
    }
    SECTION("Reserved installed-source identifier")
    {
        sourceIdentifier = "*PredefinedInstalledSource";
        expectedResult = APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_INVALID;
    }
    SECTION("Unsuitable source identifier")
    {
        sourceIdentifier = "source:id";
        expectedResult = APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_INVALID;
    }
    SECTION("Invalid identifier containing a format placeholder")
    {
        sourceIdentifier = "source:{0}";
        expectedResult = APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_INVALID;
    }
    SECTION("Unicode case-insensitive source name")
    {
        sourceName = "T\xC3\x89ST";
        requestedSourceName = "t\xC3\xA9st";
    }
    SECTION("Unscoped reset")
    {
        scopedReset = false;
    }

    std::ostringstream sources;
    sources <<
        "Sources:\n"
        "  - Name: " << sourceName << "\n"
        "    Type: Microsoft.TestSource\n"
        "    Arg: testArg\n"
        "    Data: testData\n"
        "    IsTombstone: false\n";
    if (includeIdentifier)
    {
        sources << "    Identifier: \"" << sourceIdentifier << "\"\n";
    }
    SetSetting(AppInstaller::Settings::Stream::UserSources, sources.str());

    std::ostringstream pinResetOutput;
    TestContext resetContext{ pinResetOutput, std::cin };
    auto previousThreadGlobals = resetContext.SetForCurrentThread();
    auto& logger = AppInstaller::Logging::Log();
    logger.SetEnabledChannels(AppInstaller::Logging::Channel::CLI);
    logger.SetLevel(AppInstaller::Logging::Level::Error);
    AppInstaller::Logging::FileLogger::Add(logFile.GetPath());
    resetContext.Args.AddArg(Execution::Args::Type::Force);
    if (scopedReset)
    {
        resetContext.Args.AddArg(Execution::Args::Type::Source, requestedSourceName);
    }

    PinResetCommand pinReset({});
    pinReset.Execute(resetContext);
    INFO(pinResetOutput.str());

    logger.RemoveLogger(AppInstaller::Logging::FileLogger::GetNameForPath(logFile.GetPath()));
    std::ifstream logStream{ logFile.GetPath(), std::ios::binary };
    const auto logContents = ReadEntireStream(logStream);
    if (expectedResult == APPINSTALLER_CLI_ERROR_SOURCE_NAME_DOES_NOT_EXIST)
    {
        REQUIRE(logContents.find("Cannot reset pins: source not found: " + requestedSourceName) != std::string::npos);
    }
    else if (expectedResult == APPINSTALLER_CLI_ERROR_SOURCE_DATA_MISSING)
    {
        REQUIRE(logContents.find("Cannot reset pins: source identifier is missing for " + sourceName) != std::string::npos);
    }
    else if (expectedResult == APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_INVALID)
    {
        REQUIRE(logContents.find("Cannot reset pins: invalid source identifier '" + sourceIdentifier + "' for " + sourceName) != std::string::npos);
    }

    REQUIRE(resetContext.GetTerminationHR() == expectedResult);
    auto index = PinningIndex::Open(indexFile.GetPath().u8string(), SQLiteStorageBase::OpenDisposition::Read);
    if (scopedReset)
    {
        REQUIRE(index.GetAllPins().size() == (SUCCEEDED(expectedResult) ? 2 : 3));
        REQUIRE(index.GetPin(otherSourcePin.GetKey()).value() == otherSourcePin);
        REQUIRE(index.GetPin(installedPin.GetKey()).value() == installedPin);
        if (SUCCEEDED(expectedResult))
        {
            REQUIRE_FALSE(index.GetPin(sourcePin.GetKey()).has_value());
        }
        else
        {
            REQUIRE(resetContext.IsTerminated());
            REQUIRE(index.GetPin(sourcePin.GetKey()).value() == sourcePin);
            REQUIRE(pinResetOutput.str().find(Resource::LocString(Resource::String::PinResettingAll)) == std::string::npos);
            if (expectedResult == APPINSTALLER_CLI_ERROR_SOURCE_IDENTIFIER_INVALID)
            {
                REQUIRE(pinResetOutput.str().find(sourceIdentifier) != std::string::npos);
                auto diagnostic = Resource::String::SourceIdentifierInvalid(AppInstaller::Utility::LocIndView{ sourceIdentifier });
                REQUIRE(pinResetOutput.str().find(diagnostic.get()) != std::string::npos);
                REQUIRE(pinResetOutput.str().find(AppInstaller::GetUserPresentableMessage(expectedResult)) == std::string::npos);
            }
        }
    }
    else
    {
        REQUIRE(index.GetAllPins().empty());
    }
}
