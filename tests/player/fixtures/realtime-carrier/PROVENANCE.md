# S2 compiled-RPA carrier (T-15, 2026-12-08)

## Verdict

Fix attempt update: the T-13/T-14 boundary product fixes and the T-15 S2
integration shell are recorded in [fix/README.md](fix/README.md). They remove
the two original Player blockers (capability preflight and the
`--gameplay-packed` CXC parse failure); both Player commands now reach the
compiled realtime owner and fail at the first frame sample with
`judgement.publication.invalid`. A positive Player smoke is still not available.
The carrier-only conclusion below remains the base evidence.

The compiled RPA carrier exists and is valid at the library process boundary: a
`capsule.5` compiled by the real T-13 `compilePreparedArtifact` + Writer path,
wrapped in a CXC `cuexis.gameplay-entry.v2` package, prepares and enters
`beginRealtimeGameplay` with an explicit candidate capability set.

It is **not loadable by the current `cuexis_player` CLI**. Two independent
product-side gaps block the requested Player command, and a third gap blocks the
exact `--gameplay-packed` combination. The test-side work is complete; no
product API or CLI acceptance set was changed to hide the gaps.

## Provenance

- Clean worktree: `E:\Cuexis-worktree\.agents\worktrees\s2-carrier-86518656`
  (branch `s2-carrier-86518656`, base commit `86518656`).
- Build: `candidate-debug` configured into `D:\cw-s2-build\candidate-debug`
  because the `E:` volume was full when the first build ran. The build itself is
  an ordinary candidate-debug build of the clean worktree; no product source is
  patched by the build.
- Test-only patch: [tests-patch.diff](tests-patch.diff), touching only
  `tests/cxc/gameplay_package_playback_tests.cpp`. It adds an env-gated
  `s2_carrier_generate` case and an RPA configuration variant. It is not a
  product API change.
- Generator source calls the real T-13 compiler and Writer. It does not encode
  bytes by hand or rewrite a Writer digest:
  - `gp::compilePreparedArtifact(source, {admission, docs, assets, {}}, limits)`
    with `engine[4] = gameplay.execution.t4-k4.rpa.v1`,
    `engine[5] = late.window.batch.v1`,
    `engine[1] = fact.semantic.rpa.v1`;
  - `gp::encodeCompiledCapsule(...)` (revision 5 / capsule.5);
  - `tools::compiledDirectoryRow(...)` for the CXC `gameplay-entry.v2`
    metadata closure;
  - `cxc::writeGameplayPackage(...)` for the package.
- Config is the canonical `cuexis.gameplay-configuration` v1 encoding, with the
  `calibration` token for the Player's explicit test clock.

## Delivered files

| File | What it is | SHA-256 |
| --- | --- | --- |
| [gameplay.capsule.5](gameplay.capsule.5) | Compiled RPA capsule.5 | `4ee2c292c65b52fc69e8056ab8b4647d6baa3c64e195591a1ef74b58ea5767ef` |
| [gameplay-packed.capsule.5](gameplay-packed.capsule.5) | Identical bytes for `--gameplay-packed` | `4ee2c292c65b52fc69e8056ab8b4647d6baa3c64e195591a1ef74b58ea5767ef` |
| [candidate.cxc](candidate.cxc) | CXC with gameplay-entry.v2 (capsule.5) | `76d167c2693b70665aa686ecc1e2c9ca03ffbf6b8cc62c2d548fed4b32927d8e` |
| [gameplay-configuration.json](gameplay-configuration.json) | Canonical RPA config | `cecbbb46e7924d1d03f171ca4ee075cff835d3e6e845adb35a1430b91c253e49` |
| [generate_carrier.py](generate_carrier.py) | Test-side regeneration script | — |
| [tests-patch.diff](tests-patch.diff) | Test-only generator/smoke patch | — |
| [generator-final.log](generator-final.log) | Passing generator + library smoke | — |
| [player-nopacked.out](player-nopacked.out) | Player attempt without `--gameplay-packed` | — |
| [player-packed.out](player-packed.out) | Player attempt with `--gameplay-packed` | — |
| [player-help.log](player-help.log) | `cuexis_player --help` positive control | — |

The CXC entry path is
`assets/charts/aa-main.cuexis.chart.json.capsule.5`. The package's
`cuexis.project.json` bootstrap chart path is deliberately rewritten by the test
fixture to that entry path, matching the existing CXC gameplay-entry test
fixture; it is not a chart JSON file.

## Regeneration

```powershell
python E:\Cuexis-worktree\out\review\stage-07-rr\T-15\20261208-s2-carrier\generate_carrier.py `
  --worktree E:\Cuexis-worktree\.agents\worktrees\s2-carrier-86518656 `
  --build D:\cw-s2-build\candidate-debug `
  --output E:\Cuexis-worktree\out\review\stage-07-rr\T-15\20261208-s2-carrier
```

Build the binary from the patched clean worktree first:

```powershell
cd E:\Cuexis-worktree\.agents\worktrees\s2-carrier-86518656
pwsh -NoProfile -File tools/with-msvc.ps1 cmake --preset candidate-debug -B D:\cw-s2-build\candidate-debug
pwsh -NoProfile -File tools/with-msvc.ps1 cmake --build D:\cw-s2-build\candidate-debug --target cuexis_player cuexis_cxc_tests --parallel 8
```

The generator case is hidden behind `CUEXIS_S2_CARRIER_DIR`; without it Catch2
skips the case. It writes the four carrier files and `hashes.txt`.

## Validation evidence

### Library process boundary — passes

[generator-final.log](generator-final.log) records 24 passing assertions. The
load smoke has two branches:

- `PlaybackSource::fromGameplayPacked("s2-carrier", "compiled/gameplay.packed",
  capsule.bytes, rpa, assets, provider, Presentation)` accepted the capsule.
- `PlaybackSession` with explicit candidate capabilities
  (`cuexis.chart.v5`, `cuexis.behavior.event.v2`, `cuexis.animation.clip.v2`,
  `cuexis.animation.layers.v1`, `cuexis.material.snapshot.v1`,
  `cuexis.render.visibility.v1`, `cuexis.source.cxc.v1`,
  `cuexis.gameplay.rpa.v1`) prepared and committed the source.
- `beginRealtimeGameplay({1000,100,64,"",true}, mapping, {1,1,1},
  "test.clock")` returned success and `queryGameplayStopCut` returned a live run
  (`sessionScope == 2`). This is the direct capsule.5 route.
- The CXC `gameplay-entry.v2` route loads and commits through
  `fromCxcFileGameplayEntry`, but `beginRealtimeGameplay` returns
  `judgement.session.legacy_entry_unsupported`. The generator records that as
  an expected failure; it is the measured form of gap 2 below.

That establishes that the capsule.5 bytes, RPA identities, prepared
identity/digest and realtime binding are real; the remaining failures are
Player-shell integration and the selected-entry configuration binding.

### Player command — fails

Command without `--gameplay-packed`:

```text
cuexis_player.exe --mode chart --cxc ...\candidate.cxc `
  --candidate-entry assets/charts/aa-main.cuexis.chart.json.capsule.5 `
  --execution-test-only --gameplay-configuration ...\gameplay-configuration.json `
  --gameplay-config-budget 131072,64,8192,16384,8192
```

Result: `player.failure playback.capability.preflight_failed:
Compiled capability preflight failed [diagnostic_code=playback.capability.unsupported]
[field_path=$]`.

Command with `--gameplay-packed ...\gameplay-packed.capsule.5` appended:

Result: `player.failure playback.source.cxc_invalid: CXC package loading
produced errors [diagnostic_code=json.parse.syntax_error] [field_path=$]
[byte_offset=1]`.

`--help` exits 0, so the binary itself is usable.

## Exact product gaps

1. **Player never advertises candidate Playback capabilities.**
   `app/player/src/player_execution.cpp:143-145` fills `hostOptions.session`
   capacities but never sets `SessionWorkerConfiguration.capabilities`.
   `SessionWorkerOwner` therefore constructs the historical default
   `PlaybackSession{}` (`app/execution_host/session_worker_owner.cpp:9-12`),
   whose `allCapabilities()` is the stable set
   (`engine/playback/src/playback_session_prepare_capabilities.cpp:150-162`)
   and lacks `cuexis.chart.v5` and `cuexis.gameplay.rpa.v1`. Every compiled v5
   or RPA source is rejected before load. Minimal fix: set
   `hostOptions.session.capabilities` to the candidate set in the test-only
   Player execution shell (or include the candidate IDs in the candidate build's
   default set).

2. **Selected `gameplay-entry.v2` sources lose the realtime configuration.**
   `gameplay_selected_entry_internal::fromSelected(...)` returns via
   `CompiledSourceAccess::fromArtifact(...)`
   (`engine/playback/src/gameplay_selected_entry_internal.hpp:485-553`) without
   assigning `state_->compiledConfiguration`. `fromGameplayEncoded` does assign
   it (`engine/playback/src/playback_source_gameplay.cpp:470`). Because
   `prepareLoad` only creates `state_->compiledRealtime` when
   `sourceState.compiledConfiguration` exists
   (`engine/playback/src/playback_session_prepare.cpp:542-544`),
   `beginRealtimeGameplay` falls into the legacy branch and returns
   `judgement.session.legacy_entry_unsupported`; the final generator log records
   that measured failure on the CXC route while the direct `fromGameplayPacked`
   route succeeds. Minimal fix: in `fromSelected`, set
   `compiledConfiguration = configuration` for capsule.5/graph.2 artifacts
   before returning the compiled source.

3. **`--gameplay-packed` cannot select a compiled source, and compiled attach
   cannot attach to a chart-only source.**
   With `--gameplay-packed`, the Player takes the generic chart source path
   (`fromCxcFileEntry`); our CXC has a gameplay-entry.v2 manifest and the
   project bootstrap path is the capsule, so the generic CXC reader tries to
   parse the capsule as JSON (`json.parse.syntax_error` at byte 1).
   A chart entry cannot carry capsule.5: the chart candidate validator only
   decodes static packed-chart bytes
   (`engine/cxc/src/cxc_candidate.cpp:325-...`). Even if a chart entry were
   present, the prepared chart source has no compiled runtime gameplay owner;
   `attachGameplay`'s compiled branch requires
   `p.state_->gameplay && !p.state_->gameplayContent.valid()`
   (`engine/playback/src/playback_session_gameplay.cpp:33-46`), so the compiled
   capsule cannot attach to it. Minimal product contract change: when
   `--gameplay-packed` is a capsule.5 and `--candidate-entry` names a
   `cuexis.gameplay-entry.v2` record, open through
   `fromCxcFileGameplayEntry` and skip `attachGameplay` (or make
   `fromSelected` plus the capability injection above the accepted route and
   use the same package without `--gameplay-packed`).

## What is not met

- Target A (same package chart-entry packed-chart + gameplay-entry v2) is not
  generated: a capsule.5 cannot be a chart-entry packed-chart, and the
  candidate validator rejects that substitution.
- Target B's capsule.5 artifact is generated, but no Player-consumable
  source/chart combination exists on this base; the recorded `--gameplay-packed`
  attempt fails at the generic CXC chart path for the reasons above.
- No Player-positive process evidence exists on this base. Reporting a fake
  positive or changing product/CLI acceptance would not be valid.

## Risks

- The generator depends on test-only internals and on the existing
  `gameplay_package_playback_tests` fixture; it is not a supported production
  authoring tool.
- The CXC package bootstrap points at the capsule entry path because the
  existing fixture rewrites it that way. The gameplay-entry path is the one that
  matters; the generic chart path is expected to fail.
- The build was placed on `D:` after the `E:` volume filled. The delivered logs
  include the failed first build; the final binary and generator logs are from
  the successful `D:` build.

---

## Current F506 A/B verification addendum (2026-12-15)

> **Historical scope note:** The title, verdict, delivered-file table, product-gap
> analysis and "What is not met" sections above record the 2026-12-08 T-15 S2
> snapshot only. Their conclusions (including "not loadable by the current
> `cuexis_player` CLI" and "no Player-positive process evidence") apply only to
> that snapshot; they are not conclusions about the 2026-12-15 F506 A/B pair
> documented below.

### Current subjects and verified hashes

Verified in `E:\Cuexis-latest` (`stage-7-rr`) on 2026-12-15. The stored A files
and shared configuration were verified against the Lead generation sample and
were not rewritten by this verification.

| Role | File | SHA-256 | Compiled/prepared semantic identity |
| --- | --- | --- | --- |
| A CXC package | [candidate.cxc](candidate.cxc) | `76d167c2693b70665aa686ecc1e2c9ca03ffbf6b8cc62c2d548fed4b32927d8e` | `101247afb9aba6b3184a6fdb86e3bc84d79127c13006da1d73288c6d419491bb` |
| A capsule.5 | [gameplay.capsule.5](gameplay.capsule.5) | `4ee2c292c65b52fc69e8056ab8b4647d6baa3c64e195591a1ef74b58ea5767ef` | `101247afb9aba6b3184a6fdb86e3bc84d79127c13006da1d73288c6d419491bb` |
| A packed copy | [gameplay-packed.capsule.5](gameplay-packed.capsule.5) | `4ee2c292c65b52fc69e8056ab8b4647d6baa3c64e195591a1ef74b58ea5767ef` | `101247afb9aba6b3184a6fdb86e3bc84d79127c13006da1d73288c6d419491bb` |
| B CXC package | [candidate-b.cxc](candidate-b.cxc) | `dd0d2dbf9ed6411e078bdf9196e05cee0fd8d01b8cc211aba60e5c03b0a94ef4` | `bc36f41e0408886f5417327a28a43544b0c1ac08c91b12c4d5d7090386de0fb5` |
| B capsule.5 (generator output) | `gameplay-b.capsule.5` (in the Lead sample directory; not separately committed here) | `0bad31a891d3533dd0cd01f9b124e27d29f398a267a5259f8e7c39d54f591b5f` | `bc36f41e0408886f5417327a28a43544b0c1ac08c91b12c4d5d7090386de0fb5` |
| Shared runtime config | [gameplay-configuration.json](gameplay-configuration.json) | `cecbbb46e7924d1d03f171ca4ee075cff835d3e6e845adb35a1430b91c253e49` | — |

The semantic identities above are the `compiledSemanticIdentity` values in the two
CXC `cuexis.gameplay-entry.v2` manifests, the hexadecimal capsule5 header digest
at bytes `[32, 64)`, and the `contentIdentity` reported by the real Player. The A
and B identities are distinct. The CXC manifests also record `artifactIdentity`
`4ee2c292c65b52fc69e8056ab8b4647d6baa3c64e195591a1ef74b58ea5767ef` for A and
`0bad31a891d3533dd0cd01f9b124e27d29f398a267a5259f8e7c39d54f591b5f` for B,
matching the capsule SHA-256 values above. Both manifests use entry path
`assets/charts/aa-main.cuexis.chart.json.capsule.5`, `cuexis.gameplay-entry.v2`,
`entryKind=packed-chart`, `encoding=capsule.5`, and
`compilerProfile=gameplay.author.beat-us.v1`.

### Configuration used

Both A and B use the unchanged shared canonical
[gameplay-configuration.json](gameplay-configuration.json) (SHA-256
`cecbbb46e7924d1d03f171ca4ee075cff835d3e6e845adb35a1430b91c253e49`):

- `engine[1]=fact.semantic.rpa.v1`, `engine[4]=gameplay.execution.t4-k4.rpa.v1`,
  `engine[5]=late.window.batch.v1`;
- `session[2]=gameplay.normalization.beat-us.v1`;
- `enabledCapabilities=["cuexis.gameplay.rpa.v1"]`;
- `testOnly=true`;
- `calibration=gameplay.clock-mapping.v1;A=0/1;I=0/1;rate=1/1`.

The generator compiles both artifacts with
`session[2]=gameplay.normalization.beat-us.v1` and an empty `calibration`
(`compileConfiguration.calibration.empty()` is asserted), then copies that
configuration and attaches the calibration token only for the runtime
configuration and loader/session smoke contexts.

### Generation method and trigger

The generator case is `s2_carrier_generate` in
`tests/cxc/gameplay_package_playback_tests.cpp`. It is gated by the environment
variable `CUEXIS_S2_CARRIER_DIR`; when unset, Catch2 skips the case. The final
run wrote into `E:\cx13-evidence\stage7rr-resume-20261214\lead-f506-final-20261215-162228-853-samples`.

Both A and B are produced by the normal compile and package path, with no
hand-written capsule bytes or digest rewriting:

`Fixture::carriers` -> `gp::compilePreparedArtifact` ->
`gp::encodeCompiledCapsule` (capsule.5) -> `tools::compiledDirectoryRow` ->
`fixture.request` -> `cxc::writeGameplayPackage`.

The generator uses a local copy of `realtimePackageFixture()` and patches both
authored declarations to the historical A token
`gameplay.normalization.beat-us.v1`:
`gameplay/common/normalizationProfileToken` in the chart and
`extensions/cuexis.gameplay.v3/common/normalizationProfileToken` in the core
module. The shared fixture and on-disk fixture files are not changed. A is
compiled from that source unchanged; B is compiled from the same source with only
`timing/defaultBpm` set to `121`. Outputs are `gameplay.capsule.5`,
`gameplay-packed.capsule.5`, `candidate.cxc`, `gameplay-b.capsule.5`,
`candidate-b.cxc`, `gameplay-configuration.json`, and `hashes.txt`.
`candidate-b.cxc` in this fixture directory matches the Lead sample byte-for-byte
by SHA-256.

### Reproducible commands

With `candidate-shared-debug` already built at
`E:\Cuexis-latest\out\build\candidate-shared-debug`:

```powershell
$out = 'E:\Cuexis-latest\out\review\stage-07-rr\T-15\f506-regenerate'
$env:CUEXIS_S2_CARRIER_DIR = $out
& 'E:\Cuexis-latest\out\build\candidate-shared-debug\bin\cuexis_cxc_tests.exe' s2_carrier_generate
Remove-Item Env:CUEXIS_S2_CARRIER_DIR
```

The fresh scratch directory should contain `candidate.cxc` and
`gameplay.capsule.5` with the A hashes above, `candidate-b.cxc` with the B hash
above, and the shared configuration with its hash above.

The real-process evidence run used:

```powershell
ctest --test-dir E:\Cuexis-latest\out\build\candidate-shared-debug -C Debug `
  -R "^rr_player_realtime_positive_f506_retry_reload_source_swap$" `
  --timeout 45 --no-tests=error --output-on-failure
```

### Source evidence

- `E:\cx13-evidence\stage7rr-resume-20261214\lead-f506-final-20261215-162228-853-generate.log`:
  `Filters: "s2_carrier_generate"`; `All tests passed (67 assertions in 1 test case)`.
- `E:\cx13-evidence\stage7rr-resume-20261214\lead-f506-final-20261215-162228-853-samples\hashes.txt`
  and the sample files: A capsule `4ee2c292...`, A CXC `76d167c2...`, B capsule
  `0bad31a8...`, B CXC `dd0d2dbf...`, configuration `cecbbb46...`. The repository
  A CXC, A capsule, configuration, and `candidate-b.cxc` hashes match those sample
  hashes.
- `E:\cx13-evidence\stage7rr-resume-20261214\mencius-f506-player-20261215-162705.log`:
  real `cuexis_player` markers show startup
  `contentIdentity=101247af... logicalReads=1 runEpoch=1 state=running`; Retry
  kept A with `contentIdentity=101247af... logicalReads=1 runEpoch=2 state=running`
  after `runEpoch=1->2`; Reload reported B with
  `contentIdentity=bc36f41e... logicalReads=2 runEpoch=1 state=paused`.
- `E:\cx13-evidence\stage7rr-resume-20261214\mencius-f506-ctest-20261215-162705.log`
  records `rr_player_realtime_positive_f506_retry_reload_source_swap` passed
  (1/1, 3.87 sec).

`logicalReads` is the candidate test-only logical source-resolution counter, not
an OS open count. The real-player evidence scope is a Windows candidate Shared
Debug run; concurrent TOCTOU, Release/formal entry, and physical input/audio
device coverage are outside that run.

### Real-process readiness checks

The silent Debug swap case primes A and waits for the script to verify the
replacement and publish its marker. The Player keeps pumping window events.
Time spent waiting for that marker does not advance the silent fixture or allow
gameplay capture. The existing 15-second deadline still applies. Retry, Reload
and Quit offsets start at the observed marker.

`f506_delayed_source_swap` deliberately holds the marker for at least 3.5 seconds.
It uses the same A/B identity, logical read, epoch and paused-state assertions
as `f506_retry_reload_source_swap`. Both require zero Stop and CompletedRun events.

`reload_close_failure` injects one cleanup error when F5 closes the previous run.
The second attempt completes cleanup. The process must still exit with code 1,
report the first error, and publish no replacement run. The diagnostic reports
elapsed time across all close attempts. `rendererCloseUs` measures the interval
from entry into renderer close to entry into audio close. It is `unknown` when
both boundaries were not observed. This interval is not a driver call timing.
