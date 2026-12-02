# Build a setup payload

From a reviewed public source checkout, first build the engine separately. The
packager does not compile, install, launch the game, download dependencies or edit
MO2. Place the reviewed `third-party-notices` directory next to this script,
including the OpenAL 1.19.1 corresponding source archive. Keep the upstream
`License.txt` in the repository root.

```powershell
powershell -NoProfile -File .\installer\New-SetupPayload.ps1 -EngineExe .\_build\_game\bin_dbg\AnomalyDX11AVX.exe -OutputZip .\BlackSignal-0.4-payload.zip
```

`-SdkDir` defaults to the checkout's `sdk/binaries`. Four dependency DLLs must
match the reviewed SHA-256 values. The executable hash is computed from the
supplied file, so a legitimate rebuild may have a different hash. This does not
prove that an arbitrary executable was built from the declared source tag.

The ZIP includes the engine, four DLLs, backend scripts, sanitized metadata,
license notices and OpenAL source. Discord DLL is excluded and declared as an
external dependency copied from the user's existing game installation.

The output ZIP must not already exist. A unique staging directory beside it is
always retained, including after errors. No directories are automatically deleted.
ZIP entries have stable timestamps and ordering; binary build reproducibility and
cross-runtime compression identity are separate concerns. This script produces
the backend ZIP payload, not the graphical setup executable.


Release 0.5 packaging accepts `-Version 0.5.0-preview.1 -SourceTag v0.5.0-preview.1` (matching defaults). Native banner remains 0.4-dev because the measured executable must not be rebuilt merely to relabel it.

Add `-ValidationReport <analyzer-result.json>` only with the final `black-signal-native-ab-v1` report produced by the native paired-run analyzer. Packaging requires PASS, exact executable SHA256, at least three consistent pairs, matching XML/AO treatment flags and complete native enable/no-fallback evidence. It copies a sanitized numeric VALIDATION.json and source-report digest into the payload and enables only XML/AO defaults. Missing report leaves defaults off; malformed/mismatched report fails before staging. No switch can assert validation without a report. A valid measurement is not a universal speedup or display-FPS claim.
