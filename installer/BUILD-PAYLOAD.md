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

## Graphical installer

Build the Windows Forms executable with the .NET Framework compiler:

```powershell
powershell -NoProfile -File .\installer\Build-Setup.ps1 -PayloadZip .\BlackSignal-0.4-payload.zip -OutputExe .\BlackSignal-Setup.exe
```

The build embeds the payload, its SHA-256 and the original Black Signal icon.
Run `BlackSignal-Setup.exe --self-test --report=C:\Temp\setup-selftest.txt`
to verify argument quoting, archive traversal rejection and payload checks.
`Test-Backend.ps1` provides isolated backend fixtures. `Test-SetupIntegration.cs`
exercises the actual embedded payload against temporary game/MO2 fixtures;
it requires explicit setup and local Discord DLL paths and never launches a game.
