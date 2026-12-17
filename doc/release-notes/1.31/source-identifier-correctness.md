## Bug Fixes

### Minor Bug Fixes

* Prevent `winget pin reset --source <name> --force` from resetting all pins when the source is unknown or has no identifier.
* Reject invalid external source identifiers, including reserved internal identifiers and names unsuitable for Windows filenames, before they can be used for source state or scoped pin resets.
* Prevent source identifier aliases from sharing or deleting another source's package tracking data, while preserving unambiguous existing catalogs.
* Reject source additions that reuse another source's public identifier or its storage name, and preserve existing data when removing legacy duplicate registrations.
* Repair missing identifiers in legacy preindexed source registrations without refreshing their package data.
* Reject REST sources that report a different identifier than their saved registration, including case-only changes.
* Log a deprecation warning for source policies with an empty identifier while continuing to support them.
