## Bug Fixes

### Minor Bug Fixes

* Prevent `winget pin reset --source <name> --force` from resetting all pins when the source is unknown or has no identifier.
* Reject invalid external source identifiers, including reserved internal identifiers and names unsuitable for Windows filenames, before they can be used for source state or scoped pin resets.
