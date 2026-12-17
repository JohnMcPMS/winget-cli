// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#pragma once
#include "ISource.h"
#include <winget/Settings.h>


namespace AppInstaller::Repository
{
    // Built-in values for default sources
    std::string_view GetWellKnownSourceName(WellKnownSource source);
    std::string_view GetWellKnownSourceArg(WellKnownSource source);
    std::string_view GetWellKnownSourceIdentifier(WellKnownSource source);
    std::optional<WellKnownSource> CheckForWellKnownSourceMatch(std::string_view name, std::string_view arg, std::string_view type);

    // SourceDetails with additional data used internally.
    struct SourceDetailsInternal : public SourceDetails
    {
        SourceDetailsInternal() = default;
        SourceDetailsInternal(const SourceDetails& details) : SourceDetails(details) {}

        // Copies the metadata fields to this target.
        void CopyMetadataFieldsTo(SourceDetailsInternal& target);

        // Copies the metadata fields from this source. This only include partial metadata.
        void CopyMetadataFieldsFrom(const SourceDetails& source);

        // Resets all metadata fields to their default (clean-install) state.
        void ResetMetadataFields();

        // Copies the overridden fields from the target source to this source. This is only the supported override fields.
        void CopyOverrideFieldsFrom(const SourceDetails& overrideSource);

        // Sorts by Priority with higher values coming first in the order.
        bool operator<(const SourceDetailsInternal& other) const;

        // If true, this is a tombstone, marking the deletion of a source at a lower priority origin.
        bool IsTombstone = false;

        // If true, this is an override of a source at a lower priority. An override source only defines
        // changes on top of the lower priority source, otherwise uses the same as the lower priority source.
        bool IsOverride = false;

        // If false, this is not visible in GetCurrentSource or GetAllSources, it's only available when explicitly requested.
        bool IsVisible = true;

        // Accepted agreements info.
        std::string AcceptedAgreementsIdentifier;
        int AcceptedAgreementFields = 0;
    };

    // Gets the internal details for a well known source.
    SourceDetailsInternal GetWellKnownSourceDetailsInternal(WellKnownSource source);

    // Struct containing internal implementation of the source list.
    // This contains all source data; including tombstoned sources.
    struct SourceList
    {
        SourceList();

        // Get a list of current sources references which can be used to update the contents in place.
        // e.g. update the LastTimeUpdated value of sources.
        // Hidden sources can be included for storage ownership checks; tombstones and metadata are always excluded.
        std::vector<std::reference_wrapper<SourceDetailsInternal>> GetCurrentSourceRefs(bool includeHidden = false);

        // Current source means source that's not in tombstone
        SourceDetailsInternal* GetCurrentSource(std::string_view name);

        // Source includes ones in tombstone
        SourceDetailsInternal* GetSource(std::string_view name);

        bool IsCurrentSource(const SourceDetails& details) const;

        // Persists resolved identifiers only for matching user registrations whose identifier is still missing.
        // Owns validation and reload/reapply/retry; changed or removed registrations are left untouched.
        // Writes nothing if no repair applies, and does not change source metadata.
        void RepairSourceIdentifiers(const std::vector<SourceDetails>& repairs);

        // Establishes a resolved identifier after matching the active registration and validating its namespace.
        // Persists missing user identifiers; policy identifiers are retained only in this list's memory.
        // Owns reload/reapply/retry and preserves matching in-memory policy identities across retries.
        // Rejects removed/changed registrations and different established identifiers.
        // Writes nothing for policy or an already-established matching identifier; does not change metadata.
        void EstablishSourceIdentifier(const SourceDetails& details);

        void ValidateSourceIdentity(const SourceDetails& details, bool existingSource = false) const;
        bool IsSourceIdentityShared(const SourceDetails& details) const;

        // Add requires a resolved external identifier and repeats validation after reloading settings.
        void AddSource(const SourceDetailsInternal& details);
        void RemoveSource(const SourceDetailsInternal& details);
        void EditSource(const SourceDetailsInternal& details);

        // Reset a default source: removes any user-level entry (tombstone or override)
        // and clears the source's metadata, restoring it to clean-install state.
        void ResetSource(const SourceDetailsInternal& details);

        // Save source metadata; the particular source with the metadata update is given.
        // The given source must already be in the internal source list.
        void SaveMetadata(const SourceDetailsInternal& details);

        // Checks the source agreements and returns if agreements are satisfied.
        bool CheckSourceAgreements(std::string_view sourceName, std::string_view agreementsIdentifier, ImplicitAgreementFieldEnum agreementFields);

        // Save agreements information.
        void SaveAcceptedSourceAgreements(std::string_view sourceName, std::string_view agreementsIdentifier, ImplicitAgreementFieldEnum agreementFields);

        // Removes all settings streams associated with the source list.
        // Implements `winget source reset --force`.
        static void RemoveSettingsStreams();

    private:
        // Overwrites the source list with all sources.
        void OverwriteSourceList();

        // Overwrites the source list with the current metadata.
        void OverwriteMetadata();

        // calls std::find_if and return the iterator.
        auto FindSource(std::string_view name, bool includeHidden = false);

        // Tries to find a named source from the specified origin.
        [[nodiscard]] bool TryFindSourceByOrigin(std::string_view name, SourceOrigin origin, SourceDetailsInternal& targetSourceOut, bool includeHidden = false);

        std::vector<SourceDetailsInternal> GetSourcesByOrigin(SourceOrigin origin);
        // Does *NOT* set metadata; call SaveMetadataInternal afterward.
        [[nodiscard]] bool SetSourcesByOrigin(SourceOrigin origin, const std::vector<SourceDetailsInternal>& sources);

        std::vector<SourceDetailsInternal> GetMetadata();
        [[nodiscard]] bool SetMetadata(const std::vector<SourceDetailsInternal>& sources);

        // Save source metadata; the particular source with the metadata update is given.
        // If remove is true, the given source is being removed.
        void SaveMetadataInternal(const SourceDetailsInternal& details, bool remove = false);

        // Clears all metadata for the named source and persists the change.
        void ResetMetadataInternal(const SourceDetailsInternal& details);

        std::vector<SourceDetailsInternal> m_sourceList;
        Settings::Stream m_userSourcesStream;
        Settings::Stream m_metadataStream;
    };
}
