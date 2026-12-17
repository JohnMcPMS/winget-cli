// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#pragma once
#include "ISource.h"
#include <AppInstallerProgress.h>

#include <memory>


namespace AppInstaller::Repository
{
    // Interface for manipulating a source based on its details.
    struct ISourceFactory
    {
        virtual ~ISourceFactory() = default;

        // Gets the name of the source type.
        virtual std::string_view TypeName() const = 0;

        // Creates a source object from the given details.
        virtual std::shared_ptr<ISourceReference> Create(const SourceDetails& details) = 0;

        // Resolves a saved identifier without opening or updating the source.
        virtual std::string GetSourceIdentifier(const SourceDetails& details) const { return details.Identifier; }

        // Resolves the public identifier without publishing shared source state.
        virtual bool PrepareAdd(SourceDetails&, IProgressCallback&) { return true; }

        // Adds a prepared source without changing its public identifier.
        // Return value indicates whether the action completed.
        virtual bool Add(SourceDetails& details, IProgressCallback& progress) = 0;

        // Updates the source from the given details (may not change the details).
        // Return value indicates whether the action completed.
        virtual bool Update(const SourceDetails& details, IProgressCallback& progress) = 0;

        // Updates the source from the given details (may not change the details).
        // This version is for use in automatic, background updates to the source.
        // It is done this way to preserve the signature for use with member function pointers.
        // Return value indicates whether the action completed.
        virtual bool BackgroundUpdate(const SourceDetails& details, IProgressCallback& progress)
        {
            return Update(details, progress);
        }

        // Removes the source from the given details.
        // Return value indicates whether the action completed.
        virtual bool Remove(const SourceDetails& details, IProgressCallback& progress) = 0;

        // Gets the factory for the given type.
        static std::unique_ptr<ISourceFactory> GetForType(std::string_view type);
        // Returns nullptr for unsupported types.
        static std::unique_ptr<ISourceFactory> TryGetForType(std::string_view type);
    };
}
