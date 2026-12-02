# Binary-only upgrade and rollback

The existing installer Apply/Validate and uninstall-style Rollback remain unchanged. Upgrade explicitly with the new package's Update-Engine.ps1. Its default Validate mode performs no writes:

```powershell
powershell -File .\Update-Engine.ps1 -GameRoot '<Anomaly folder>' -MO2Root '<MO2 folder>' -PackagePath '<extracted package>'
powershell -File .\Update-Engine.ps1 -Mode Apply -GameRoot '<Anomaly folder>' -MO2Root '<MO2 folder>' -PackagePath '<extracted package>'
```

Install-Engine.ps1 also accepts explicit -Mode Update and -Mode RollbackUpdate. The GUI install/update button uses Auto: a different managed version selects Update; the same version retains the verified repair path. A separate button restores the previous version and never invokes uninstall-style Rollback. The existing desktop shortcut keeps its stable target; update does not create an additional shortcut.

The updater verifies the old installed binaries and isolation config, new payload hashes, ordinary profile, external Discord dependency and idle processes. It stages a complete new binary directory on the game volume, retains the original profile backup and filesystem config, and switches directories. The previous binary directory is retained under a unique update-backup name. No private settings, saves, shader cache or original game files are copied over or removed during update.

To restore the previous executable and dependencies while keeping current private saves/settings:

```powershell
powershell -File '<Anomaly folder>\bin-blacksignal\Update-Engine.ps1' -Mode Rollback -GameRoot '<Anomaly folder>' -MO2Root '<MO2 folder>'
```

Rollback preserves the displaced newer binary directory too. Repeated updates retain a chain of previous versions. Failed staging remains inspectable; a normal rename/validation exception restores the previous binaries. No cleanup is automatic. Power loss between the two directory renames requires manual recovery from the uniquely named backup (appdata is still untouched); these renames cannot form one filesystem transaction. A later game's save format may not be readable by an older engine: binary rollback cannot promise save-format compatibility or rewind gameplay.

## Release gate

A release may opt into launcher defaults only after native A/B validation, by setting these package.json fields:

```json
"native_ab_validated": true,
"default_launch_flags": ["-bs_xml_cache", "-bs_ao_compute"]
```

The launcher/updater reject unsupported defaults or missing validation. Existing 0.4 manifests without these fields retain previous defaults. The boolean records the release maintainer's decision, not an independently verified benchmark signature. No production manifest was changed by this work, and New-SetupPayload does not assert validation automatically. Hashes provide integrity relative to the manifest, not authenticity of an untrusted download.

## Fixture verification

Run `powershell -File .\Test-Update.ps1`. It uses GUID temporary fixtures with explicit game/MO2/package roots, fake binaries, no process launches and no shortcuts. It verifies corrupted payload rejection, process guard, unvalidated flags rejection, no-write validation, injected rename failure recovery, save/settings/profile backup preservation, successful binary replacement, optimized launcher arguments, rollback path guard, and post-update save retention. Fixtures are retained for inspection. No production installation is invoked.
