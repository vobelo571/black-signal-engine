# Foliage volume research

**Прототип более рельефных кустов.** Проверен на одном семействе в Баре. В установленную версию не включён: прибавка объёма небольшая, а куст становится чуть менее густым. Вся листва пока не переработана.

Source-only experiment, **not an installed feature of Black Signal 0.5**. The production 0.5 engine and ordinary profile are unchanged by this pilot. Candidates have been activated only in an isolated QA profile; these command-line tools themselves only generate new output directories.

The current geometry trial targets **one known bush material/range family in Bar**, shared by its instances. It does not improve every tree, grass model, map or distant LOD. The gentler 1.25 depth factor completed six isolated QA runs. The visual gain remains modest and subjective: slightly more relief, with some loss of apparent density. It is not accepted for production.

## Included research

- `inflate_fans.py`: hash-pinned pilot for existing five-vertex, four-triangle bush fans. It moves only an existing center farther from the four boundary corners and rotates authored normal/tangent frames. It preserves vertex/index counts, outer corners, UV/wind/alpha data and checked original instance bounds. Factors are restricted to 1.0–1.6; pass the intended factor explicitly (the historical tool default is 1.5).
- `normal_cards.py`: earlier shading-only experiment for isolated planar static leaf cards with an explicitly selected shader. It changes packed normal/tangent/binormal components, not positions, silhouettes, parallax or geometry shadows. It is not the current geometry trial.
- `shader-helpers/`: independently authored, default-off math helpers from earlier shading proposals. These are separate research alternatives; the current geometry comparison uses the original shaders. They are not complete shaders or an automatic integration patch.
- `test_*.py`: generated synthetic topology and packed-vertex fixtures; no game assets are embedded.

Earlier shader-only comparisons did not demonstrate convincing extra volume. A 1.5 geometry trial visibly changed the bush into more protruding, irregular clumps, but also opened gaps and exposed branches. The assessment was mixed, rather than a clear quality improvement. Single static views cannot establish motion stability, LOD transitions or performance.

## Local research use

Python 3.9 or newer, standard library only. Obtain the source level files from your own compatible installation. The known-bush generator rejects inputs whose SHA-256 values differ from its pinned source pair. The repository does not distribute these assets or grant rights to redistribute generated copies.

Generate into a **new disposable directory outside the source directory**, never into your active game/profile:

```text
python -B inflate_fans.py --level <source-level> --geom <source-level.geom> --output <new-isolated-output> --factor 1.25
```

This produces copied level metadata, patched geometry and a local report. It neither edits the original files nor enables a mod. The report status `GENERATED_NOT_ACTIVATED` describes that invocation, not the subsequent history of manually staged QA candidates. No installation instructions for production are provided because this is an unresolved experiment.

Synthetic checks, run from this directory:

```text
python -B -m unittest test_normal_cards test_inflate_fans -v
```

Unchanged vertex counts do not guarantee unchanged GPU cost: shape changes may affect alpha overdraw, occlusion and shadows. Asset bounds checks do not prove acceptable silhouettes, wind, collision alignment, distant LOD or other camera angles. Evaluate those before proposing a release feature.

## Publication scope

Only authored tools, synthetic tests and standalone helper headers are included. No `level`, `level.geom`, textures, complete third-party VS/PS shaders, compiled shaders, private paths, camera plans, raw reports, logs or screenshots are distributed here. External shader integration and game-asset redistribution require their own permission review. Repository licensing applies to the included source; this directory conveys no additional rights to third-party game content.

## Paired check: not accepted

Three paired runs at 1080p on RTX 2080 Ti / Ryzen 7 7800X3D showed longer mean rendered-engine frame intervals in every pair: +0.326%, +1.166%, +2.087%. The median paired difference was +0.143 ms (+1.166%). These are engine timing measurements, not display FPS.

The comparison is **LIMITED_WEATHER_MISMATCH**: camera, executable, launch settings and geometry counts matched, but captured lighting colors differed and simulation time was not reliably frozen. Screenshot requests were outside measured windows. The observed small slowdown does not isolate a causal geometry cost, and it does not support a zero-cost claim.

Together with the mixed visual result, this pilot is **rejected for production**. The ordinary profile and installer retain their original foliage. See [sanitized measurements](bush-depth125-performance.json). Eleven synthetic unit tests passed.
