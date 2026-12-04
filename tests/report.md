# VC2V recovery report and M0 runtime debt register

## 9.2 — BM-015 workspace recovery

The workspace reset left the active branch at `ea8d135c2293259488bd96e59f29cb064ec7dbdf` with a dirty tree. The previously reported recovery, M1a/M1b/M1c, and M2a commit objects—including the user-designated canonical M1c hashes—were not present in the current local object database; do not treat those historical hashes as ancestors of this checkout. Their source files were present in the dirty tree and were preserved. The current cumulative source snapshot is recorded on the authorized branch `arena/20e51ae2-revc` by `VC2V-M2B-001` (`c174f47fb06f24e550d4c75a2f18f5e276338866`), which includes the preserved M0/M1/M2a source snapshot plus current M2b changes (43 paths, including the header used for syntax-only checks). The historical table below records what the earlier report attributed to those commits; the user-confirmed M1c source acceptance is unchanged, but the local Git object/history discrepancy remains explicit.

### Initial inventory — all 24 unique paths

**(a) Independent GL3 toggles (13 paths; `src/core/main.cpp` also has capture integration):**

- `src/core/main.cpp` — GL3 toggle argument dispatch and startup CSV; also shared with the capture runner.
- `src/core/re3.cpp`
- `src/extras/custom/CustomSky.cpp`
- `src/extras/custom/CustomTimecycle.cpp`
- `src/extras/postfx.cpp`
- `src/renderer/Clouds.cpp`
- `src/renderer/GL3Atmosphere.h`
- `src/renderer/Renderer.cpp`
- `src/renderer/Shadows.cpp`
- `src/renderer/SunShadowMap.cpp`
- `src/renderer/WaterLevel.cpp`
- `tests/BrGraphicsParityTests.cpp`
- `tests/GL3AtmosphereTests.cpp`

**(b) Capture runner and plan contract (8 paths; `main.cpp` shared with group a):**

- `src/core/main.cpp` — capture argument and frame/process hooks.
- `src/core/main.h` — screenshot declaration.
- `src/extras/custom/V2VCapture.cpp`
- `src/extras/custom/V2VCapture.h`
- `src/extras/custom/V2VCapturePlan.h`
- `tests/CMakeLists.txt` — capture test registration.
- `tests/V2VCapturePlanTests.cpp`
- `docs/vc2v-capture-plan-v1.md`

The capture plan supports placeholder coordinates with `verified:false` and validates each camera/target vector against declared `world_bounds`. It does not claim the placeholder viewpoints are verified for the game world.

**(c) Windows workflow (1 path):** `.github/workflows/v2v-windows-build.yml`.

**(d) Runtime checklist (1 path):** `docs/vc2v-runtime-capture-checklist.md`.

**(e) Other / report and decision record (2 paths):** `DECISIONS.md`, `tests/report.md`.

Total unique working-tree paths: 13 + 8 − 1 shared `main.cpp` + 1 + 1 + 2 = **24**.

### Recovery commits

| Recovery commit | Content | Full commit |
|---|---|---|
| VC2V-M0-RECOVERY-001 | Independent GL3 toggles and unit coverage | `1e605a996e3858c86b18bfbf3e7fbda163cf6e70` |
| VC2V-M0-RECOVERY-002 | PILOT-12 capture runner, parser/tests, plan format | `1d228a6a16add852d3a4c486e42dcebddff9d13e` |
| VC2V-M0-RECOVERY-003 | Windows build workflow | `4bb08a1adbc0a93f7adfffb2e9486c29da63144d` |
| VC2V-M0-RECOVERY-004 | Runtime capture checklist, updated to v1.2.5 PILOT-12 and `[DEBT]` status | `e210b12c7c269e0a963f0aa8f05d2152ce67a73b` |
| VC2V-M0-RECOVERY-005 | This inventory/test/debt report and BM-015 decision record | `56d238498bc933d62cc66b7a65d974d389c55e3f` |

### Verification and backup status

- Focused M0 capture/GL3 tests: `gl3_shader_tests`, `gl3_atmosphere_tests`, `v2v_capture_plan_tests` — **3/3 passed**. After M1a, these plus `gl3_physical_light_tests` — **4/4 passed**.
- Current CTest registration after M1a: **65 tests** (the earlier recovery snapshot had 64; this is not a 48-test registration). Default, non-Release build: **59 passed, 6 not run** because their build targets fail. All six failures were compared against a detached worktree at baseline `ea8d135c2293259488bd96e59f29cb064ec7dbdf` using the same targets; all six reproduce there and are classified pre-existing, not M1a regressions. Exact causes are listed under “Known baseline build issues.”
- C++11 syntax-only checks passed for capture code and, after M1a, `src/core/re3.cpp` plus `src/renderer/Renderer.cpp` under GL3/LIBRW/SDL2 defines.
- The Windows workflow YAML was restored and its pinned revisions checked; no GitHub Actions run or Windows artifact is claimed.
- `git diff --check` passed.
- **Backup-push cancellation:** customer decision dated 2026-12-02 supersedes the previous BM-013 backup requirement. No push or merge is required; the customer accepts local-history-loss risk. Nothing in the `34f67ca` remote content was modified.

## 9.2 — M1a physical-light implementation

**Canonical hashes after BM-015:** source snapshot `c174f47fb06f24e550d4c75a2f18f5e276338866`; report `ff2aeff2e0c11df3d19d7d9bd5e5071913ee695b`.

**Delivered:** GL3-only `light_phys` layer, read from `[Lighting]` config keys; `light_phys.enabled` is initialized `false` and not persisted or enabled by default. Added the 24 hourly §14 clear-weather rows, linear interpolation with midnight wrap, temperature anchors/interpolation, §19 weather multipliers and transition blend, and bounded HDR conversion. When enabled, the computed sun energy/temperature/weather shadow factor is blended into existing GL3 sun parameters and ambient sky/bounce plus moon term into the existing ambient parameter. When disabled, `Apply` returns the original light values unchanged. No auto-exposure or gameplay code was changed. Config and implementation assumptions are documented in `docs/vc2v-m1a-physical-light.md` and `DECISIONS.md`.

**Specification note:** the v1.2.7 attachment was not present in the workspace upload directory during this run. The requested §14/§19 numeric rows and temperature notes were supplied inline and were used; the matching §14/§19/§24 tables in the available v1.2.5 file 02 were cross-checked. The separate noon reference is 100,000 lx, while the actual §14 12:00 key is 85,000 lx; the reference is used as normalization, not substituted for the hourly table value. The 19:00 hour note 2,800K is used for that hourly key; 2,200K sunset reference is preserved separately. The HDR ceiling defaults to 12.0 from file 02 §8.2 and is configurable; R-063 itself gives a qualitative range requirement.

**Checks:** `gl3_physical_light_tests`, `gl3_shader_tests`, `gl3_atmosphere_tests`, `v2v_capture_plan_tests` — **4/4 passed**. The full non-Release CTest run after M1a registered 65 tests: **59 passed, 6 not run**. Syntax-only GL3/LIBRW/SDL2 checks passed for `src/core/re3.cpp` and `src/renderer/Renderer.cpp`. These are source/unit tests, not Windows build/runtime evidence; M0 debt remains open.

## 9.2 — M1b CSM tuning/configuration

**Canonical hashes after BM-015:** source snapshot `c174f47fb06f24e550d4c75a2f18f5e276338866`; report `ff2aeff2e0c11df3d19d7d9bd5e5071913ee695b`.

**Status:** implementation and focused unit verification added locally; no runtime/visual acceptance is claimed. This follows the accepted M1a commits on `arena/20e51ae2-revc`.

**Delivered:** `src/renderer/CSMTuning.h` defines defaults for four far boundaries (25/80/200/500 m, representing `[0,25]`, `[25,80]`, `[80,200]`, `[200,500]`), atlas 4096, four cascades, bias 1.5/2.5/4/8 texels, and far update interval 2. Config parsing accepts `[csm]` values `range1..range4`, `cascades`, `atlas`, `bias1..bias4`, `far_update_interval`, plus `[csm_snap] enabled`; malformed values are ignored and invalid numeric/range combinations sanitize to defaults. `csm_snap.enabled` initializes OFF. With it OFF, the existing `SunShadowMath` snap block remains the same operations and order as before M1b. With it ON, the current single shadow setup uses the configured texel-world step for XY light-space quantization and configured bias for the existing pass. Cascade boundary, log/linear split, and cadence helpers are testable in the header.

**Architecture limitation at the M1b checkpoint (superseded by M1c below):** at that commit, `CSunShadowMap::Render` still issued one pass into the existing map; the M1b code alone did not add a 4096 atlas, four cascade renders, or runtime scheduling. The following M1c section records the subsequent integration. No PCF kernel, caster composition, or shader comparison code changed in M1b.

**Checks:** `sun_shadow_lighting_tests` rebuilt and passed, including default boundaries, config parsing/fallback validation, texel-grid quantization, cadence helper, and a byte-for-byte comparison of the legacy OFF setup with an explicit disabled call. The initial `src/core/main.cpp` syntax attempt lacked GLFW headers; this was subsequently resolved for M2a by adding the official GLFW 3.3.2 public header for syntax-only use. The successful follow-up checks are recorded below. No Windows build or runtime/image acceptance is claimed.

## 9.2 — M2a light catalog and GL3 punctual-source capacity

**Canonical hashes after BM-015:** source snapshot `c174f47fb06f24e550d4c75a2f18f5e276338866`; report `ff2aeff2e0c11df3d19d7d9bd5e5071913ee695b`.

**Delivered:** added `config/lights_catalog.ini` with all 40 LT-01…LT-40 §6 rows copied literally from the available 02 v1.2.5 table. The parser validates the full ID set, rejects duplicate IDs, validates P/S/R, lux/temperature/radius/shadow fields, and preserves the two literal source exceptions (`LT-39` temp `цвет`; `LT-40` lux `см. 7`). Missing or malformed files select the embedded matching 40-record fallback and log a warning instead of crashing/emptying the catalog. `[Lighting] lights_catalog.enabled` accepts `on/off`, `true/false`, `1/0` and defaults OFF.

When enabled, the existing VC `CPointLights` scene emitters are ranked with a 48-source ceiling, distance and directional priority, an existing `castExtraShadows` importance proxy, and a front-facing/off-screen penalty. Selected sources are passed through the existing GL3 scene-light uniforms; deselected sources retain a slot during a 0.2-second fade-out. OFF keeps the original 8-source selection path. GL3 engine buffers, uniform sizes and shader arrays were extended to 48. Added the class-to-source-family correspondence scaffold in `GL3LightCatalog.h`; it creates no new `CPointLights::AddLight` calls. No R/rect/streak output, source animation, or wave scheduling was added.

**Scope note:** current game emitter records do not identify their LT catalog class. The 40 rows and mapping scaffold therefore do not claim that every static map fixture is newly emitting a live source, and catalog lux/temperature remain metadata rather than overwriting existing emitter color/intensity. The ON path forwards more of the existing source list; a future source-tagging integration/runtime review is still needed to validate per-class values and map coverage. No visual/runtime claim is made under BM-014.

**Verification:** `gl3_light_catalog_tests` built and passed: 40 external entries, literal exceptions, duplicate rejection, range rejection, missing-file fallback, mapping presence, selection priority and fade arithmetic. `sun_shadow_lighting_tests` passed. `GL3ShaderTests.py` ran 10 checks (3 skipped due optional validator/tool). C++11 syntax-only checks passed for capture `src/core/main.cpp`, `src/core/re3.cpp`, `src/renderer/Renderer.cpp` (with GL3/OpenGL path enabled), `vendor/librw/src/engine.cpp`, and `vendor/librw/src/gl/gl3device.cpp`. GLFW 3.3.2's single public `glfw3.h` was downloaded from the official GLFW tag and is present at `third_party/glfw/include/GLFW/glfw3.h` solely for syntax checks; it is not linked or built. `GLFW_INCLUDE_NONE` avoids an unrelated system GL header dependency. `git diff --check` passed. No Windows build/runtime/image acceptance is claimed.

### Known baseline build issues — all six targets reproduced on `ea8d135`

A detached worktree at `ea8d135c2293259488bd96e59f29cb064ec7dbdf` was configured separately, and the same six unavailable test targets were built there. All six failures reproduce on baseline and are classified **pre-existing**, not regressions from recovery or M1a.

| Target(s) | Baseline result | Failure |
|---|---|---|
| `txd_store_capacity_tests`, `sky_vehicle_txd_tests` | Reproduced | Linker: undefined `CVehicleModelInfo::ms_pLightsTexture` and `ms_pLightsOnTexture`. |
| `sa_vehicle_collision_load_tests` | Reproduced | Linker: undefined `CVehicleStructure::CVehicleStructure()`. |
| `particle_cfg_tests` | Reproduced | Linker: undefined `re3_assert(char const*, char const*, unsigned int, char const*)`. |
| `ped_subsystem_compat_tests`, `android_ped_subsystem_compat_tests` | Reproduced | Compile: missing `eEventType.h` included by `PedIntelligence.h`. |

## 9.2 — M2b LT mapping and active-limit single source

**Implementation commit:** `VC2V-M2B-001` — canonical source snapshot `c174f47fb06f24e550d4c75a2f18f5e276338866`; report `ff2aeff2e0c11df3d19d7d9bd5e5071913ee695b`. The user has now declared M2b source-accepted. The snapshot includes the preserved M0/M1/M2a source together with M2b (43 paths, including the syntax-check header); previous worktree-loss hashes are superseded. Runtime/visual acceptance remains separate and is not claimed.

**Delivered:** `config/lt_mapping.ini` contains all 40 LT-ID bindings as explicit `placeholder_LT-NN` keys with `verified=false`. These are inert placeholders, not claims that a map point or live VC emitter has been identified. Inspection confirms `CRegisteredPointLight` has no LT ID or stable source-class field; the runtime hook therefore recognizes only explicit emitter keys (`CRegisteredPointLight.point` / `.directional`). Unless a future verified mapping uses one of those keys, the live emitter keeps its original RGB/radius and emits a once-per-kind R-046 warning. No position/radius heuristic is treated as LT identity. The warning/fallback path does not crash.

A verified binding resolves the LT catalogue entry and applies its radius, temperature tint, and numeric lux as the renderer's provisional `lux / 100` linear-intensity scale. Literal non-numeric source exceptions are not fabricated: fields that cannot be parsed do not replace the existing corresponding color data. The existing shader attenuation expression, M2a ranking order, configured active limit behavior, and 0.2-second fade arithmetic are unchanged. The class map does not create emitters or map points. Runtime confirmation of LT-ID ↔ map-point ownership remains open as M2B-DEBT-01.

**DF-001:** `config/lights_catalog.ini` now has the sole active-source setting `max_active=48`; the runtime parser reads it, validates it against the separate 64-element storage capacity, and uses it as the catalog-enabled selection ceiling. The M2a 48 ceiling was removed from source-level arrays, API clamp, uniform declarations, shader loops and test expectations. Those backing arrays use a larger storage capacity; `max_active` is not repeated in another config or in code. If the catalogue file is invalid/missing, its embedded fallback uses storage capacity and logs a warning rather than embedding another copy of the configured value.

**Tests/checks:** `gl3_light_catalog_tests` rebuilt directly with C++11 and passed, covering mapping-file load and 40 false placeholders, duplicate mapping keys, unknown LT-ID rejection, unknown/unverified emitter preservation, verified lux/temperature/radius application, no-op byte equality for the OFF parameter transformation, duplicate active-limit rejection, existing catalog parsing/fallback, ranking and fade arithmetic. `GL3ShaderTests.py`: 10 checks, 7 passed and 3 skipped (optional tools unavailable). C++11 syntax-only checks passed for `Renderer.cpp`, `re3.cpp`, `vendor/librw/src/engine.cpp`, and `gl3device.cpp` using the repo's GL3/GLFW/GLAD includes. `git diff --check` passed. These are source/unit checks only; they do not establish runtime image equivalence or live map-point mappings. The shader's attenuation formula was not modified. No Windows build/runtime/image acceptance is claimed.

## 9.2 — M1c four-cascade CSM integration

**Canonical hashes after BM-015:** source snapshot `c174f47fb06f24e550d4c75a2f18f5e276338866`; report `ff2aeff2e0c11df3d19d7d9bd5e5071913ee695b`.

**Status:** source implementation and focused checks are complete and the user has accepted M1c source acceptance. No Windows/runtime or visual acceptance is claimed; DF-002 keeps runtime acceptance separate.

**Delivered:** `csm.enabled` is read from `[csm]` and defaults OFF. When enabled, the GL3 path allocates a fixed 4096×4096 depth atlas divided into four non-overlapping 2048×2048 tiles. The configured default light-space distance boundaries are 25/80/200/500 m; fragments at a split stay in the nearer cascade and fragments beyond 500 m return unshadowed visibility (no shadow-map hole). Per-cascade matrices, splits, camera/light-space data and bias are sent to the fragment shader. Atlas viewport/scissor state is restored after each tile pass. Cascades 1–2 update every frame; 3–4 follow `csm.far_update_interval` (default 2), retaining their existing tile on skipped frames. Atlas allocation/render failure falls back to the legacy single-map pass. PCF tap kernels, the caster lists, and the softness model were not changed. The shader's CSM branch is guarded by a zero-default mode uniform, while the CSM-off render path continues through the existing single-pass setup.

The atlas size is deliberately fixed at 4096 while CSM is enabled; non-default `csm.atlas` values sanitize back to 4096. Per-cascade world texel size is computed against a tile's 2048-pixel resolution, not the full atlas resolution. `[csm_snap] enabled` remains OFF by default and applies M1b snapping/bias tuning to each cascade when enabled.

**Focused verification:** `sun_shadow_lighting_tests` passed, covering 2×2 atlas tiling/non-overlap, per-cascade texel-world density, all split boundaries and >500 m fallback, config sanitization, cadence and snapping, plus a byte-for-byte `memcmp` comparison of the legacy OFF setup against explicit OFF setup. `GL3ShaderTests.py`: 10 tests, 7 passed and 3 skipped (optional validators unavailable). C++11 syntax-only checks passed for `src/core/main.cpp`, `src/core/re3.cpp`, `src/renderer/SunShadowMap.cpp`, and `vendor/librw/src/gl/gl3device.cpp` with GL3/LIBRW and the canonical GLFW 3.3.2 public header; GLFW is header-only for this check, not built or linked. Shader include generation was checked and `git diff --check` passed. These are not a full game build or runtime/image evidence.

## 9.2 — M3a water-only SSR probe

**Implementation:** `VC2V-M3A-001` — `6f754e8f3c7c3b729e3355094b99d37e8da0bdc3`; source accepted by the user. The accepted-hash index is `docs/vc2v-accepted-hashes.md`. Scope is limited to the existing GL3 water shader. `config/ssr.ini` owns all tunable SSR values and `enabled=off` is the default. When disabled, the shader's new SSR branch remains inactive and no history textures are captured or bound. No SSR was added to the shared world shader or other materials.

**Delivered:** two ping-pong half-resolution color/depth history targets are captured before the water pass. The water shader reads only the prior frame's target, projects a reflected ray through that depth, performs configured depth marching and binary refinement, rejects thickness misses and normals with `dot(hitN, ray) > 0`, samples matching prior-frame color, and applies configured screen-edge/distance fade. A valid planar/sky water reflection remains the fallback. This is a history input, not TAA accumulation. Allocation and matrix-inversion failure suppress SSR for that frame.

**Checks:** `gl3_ssr_tests` compiled directly with C++11 and passed synthetic plane, depth-step, slope, hit/miss, screen-boundary, binary-search convergence, edge/distance fade, thickness, normal-rejection, configuration and OFF-byte-no-op checks. `GL3ShaderTests.py` passed 10 checks (7 passed, 3 skipped because optional GLSL tools are unavailable); mobile water contract validation includes the new helper source. C++11 GL3/GLAD/GLFW syntax-only checks passed for `WaterLevel.cpp`, `re3.cpp`, and `Renderer.cpp`. CMake could not be run because `cmake` is not installed. No GL driver shader compile, full game build, runtime image or GPU timing is claimed. The OFF byte comparison is the CPU-side composite no-op, not a captured frame-pixel comparison.

## 9.2 — M4a physical SkyDome (Preetham/Perez)

**Canonical accepted commits:** source `VC2V-M4A-001` — `6ef85ffbc065b50e1977f30f653a81f864cdc396`; report `VC2V-M4A-REPORT-001` — `733dc101b0f97de7ca36c23e794005734eb8010e` (user-confirmed). Source/unit/syntax evidence is recorded separately from runtime/visual acceptance; no M4a runtime debt is created solely by this source implementation.

**Delivered:** `[sky_phys] enabled=off` is the default in `config/sky_phys.ini`; malformed/missing configuration leaves the feature off. Only the GL3 procedural SkyDome callback is connected. The shader evaluates the configured Perez/Preetham angular distribution using view elevation and sun angular separation; sun elevation comes from the active timecycle sun vector. Clear-weather hourly haze uses all 24 §4 §6 timecycle values with linear hourly interpolation and midnight wrap; §4 §7.2 weather `haze_mult` is interpolated across old/new weather and multiplies the hourly haze. M1a `GL3PhysicalLight::Evaluate` supplies hourly/weather-adjusted `sun_lux`, used to scale sky radiance and the direct disk. The disk uses configured 0.53-degree radius, limb darkening 0.6, and the −0.5-degree visibility limit. Model coefficients, turbidity, color parameters, safety bounds, haze values and HDR cap are config-owned; HDR contributions are bounded by `hdr_limit` (12 by default). Moon/stars/cloud rendering stays on the existing SkyDome shader paths.

**OFF behavior:** the CPU legacy-color selector returns original values by byte-preserving copy and is covered by `memcmp`. The shader retains the legacy color equations and legacy disc when the new switch is off. This is synthetic OFF-path evidence, not frame capture/pixel identity.

**Checks:** `gl3_preetham_sky_tests` compiled directly with C++11 and passed: noon > sunset > −6-degree zenith luminance, brighter/warmer clear-noon horizon, finite RGB for every integer elevation pair from −90 to +90 degrees, haze/weather interpolation, configured sun-disk visibility, HDR bounds, and OFF byte comparison. `CustomSky.cpp` and `Renderer.cpp` passed C++11 GL3/LIBRW syntax-only checks using GLFW 3.3.2 declarations and `GLFW_INCLUDE_NONE`. `GL3ShaderTests.py`: 10 tests, 3 skipped for unavailable optional shader validators. `git diff --check` passed. CMake is not installed; the focused test was run directly. No target game build, GL driver compile/link, runtime image comparison, visual acceptance, or performance result is claimed.

## 9.2 — M4b night-wave city lighting

**Source commit:** `VC2V-M4B-001` — `ae43d97bda5eb6405308181b5f23ae48f86d785c`. **Report commit:** `VC2V-M4B-REPORT-001` (this commit; the resulting commit ID is available in Git history). M4a’s previously user-accepted canonical hashes remain unchanged: source `6ef85ffbc065b50e1977f30f653a81f864cdc396`, report `733dc101b0f97de7ca36c23e794005734eb8010e`; this section reports M4b only.

**Delivered:** `config/night_wave.ini` owns the full `[night_wave]` schedule, with `enabled=off` by default. The config parser requires every value and disables the feature on missing/invalid input. Clear-weather activation begins below −2° and release begins above +2°; rain/storm/fog use +2° activation and +4° release, with progress held inside each hysteresis band. The configured six-stage order is Downtown → Vice Beach → Ocean Drive → docks → airport → suburb, at 15-second intervals and no more than 90 seconds total. Street, delayed-window and final-neon fades are separately configurable. The same progress ramp runs backwards at dawn: neon is the final night stage and therefore fades first, followed by the districts in reverse order. LT-07…LT-09 traffic-signal IDs are excluded.

The GL3 renderer samples sun elevation from the existing timecycle sun vector, uses scaled game timestep, looks up information-zone labels, and applies a source multiplier in both the M2b catalog-light and existing `CRegisteredPointLight` forwarding paths. It uses only verified M2b mapping rows and configured LT-ID groups; it does not infer identities for placeholders. All 40 current M2b bindings are `verified=false`, so live emitter/zone coverage still depends on resolving M2B-DEBT-01; the source integration is present, but no runtime coverage is asserted. Unknown IDs and zone labels remain unchanged.

**OFF contract:** the renderer routes RGB through `OffNoop`; when disabled it returns the original color bytes without multiplying channels. The synthetic `memcmp` check covers the selector. It is not a captured-frame identity test. M0/visual runtime acceptance is not claimed.

**Checks:** `gl3_night_wave_tests` built directly with C++11 and passed tests for clear/wet thresholds, hysteresis, interval order, duration ceiling, fade/window timing, morning reverse order with neon first, traffic/unknown-source exclusions and OFF-byte identity. C++11 GL3/LIBRW syntax-only checks passed for `Renderer.cpp` and `re3.cpp` using the repository’s GLFW 3.3.2 header setup. `git diff --check` passed. CMake is not installed, so the registered CMake target was not configured. No GL driver/runtime/visual validation is claimed.

**Repository-history note:** the active checkout’s Git history contained only the `ea8d135` base while previously accepted M1–M4a source was present as dirty/untracked workspace content. To keep the M4b source commit self-contained, `VC2V-M4B-001` snapshots that existing source tree together with M4b. This does not replace or re-report the accepted M4a canonical hashes above.

## M0-DEBT — all runtime criteria remain open

BM-014 and DF-002 remain in force. Source, unit-test, syntax-check, or CI evidence does not close any MA runtime criterion. Close MA-001…MA-009 together during the agreed M0 runtime session on a runnable Windows GL3 build; until then every row remains `[DEBT]` and M0 is not accepted. M1c is source-accepted, so the source portion of M1B-DEBT-01 is closed; its runtime evidence remains open below. M2a/M2b user confirmation closes M2A-DEBT-01 at source level; M2B-DEBT-01 remains an independent runtime debt. M3a is user source-accepted but its exact runtime debt remains open. M4a was user source-accepted earlier; it adds no separate runtime debt. M4b has source/unit/syntax evidence only, makes no runtime claim, and relies on M2B-DEBT-01 for unresolved LT-ID/map-point identity rather than adding a duplicate identity debt.

| ID | Status | Closure condition / required evidence |
|---|---|---|
| M1B-DEBT-01 | [RUNTIME-DEBT] | **Source portion closed by M1c source acceptance.** At the M0 closure runtime session, confirm all four cascades, snapping, bias and cadence on the runnable target together with MA-002 and MA-004. Keep this runtime row in every report until that session supplies evidence. |
| M2A-DEBT-01 | [CLOSED — SOURCE] | Closed by the user's M2b source acceptance: DF-001 is satisfied (`max_active` has one config source and code reads it); the mapping scaffold, 40 placeholder bindings and fallback/warning checks are delivered. This is not runtime/map-point acceptance. |
| M2B-DEBT-01 | [RUNTIME-DEBT] | Correctness of LT-ID ↔ map-point associations (all 40 currently `verified=false`) must be confirmed in a runtime session. Until verified IDs are supplied, catalog lux/temperature/radius are not applied to the live emitters. Keep this debt open until runtime evidence. |
| M3A-DEBT-01 | [RUNTIME-DEBT] | **Побайтовая идентичность off-кадров и корректность SSR-отражений подтверждаются в runtime-сеансе.** This remains open until confirmed in the target runtime session; synthetic OFF tests do not close it. |
| MA-001 | [DEBT] | Record baseline FPS and timings for existing systems on the fixed target machine/build; include backend, build identity, environment, and capture methodology. |
| MA-002 | [DEBT] | Run and record independent sky / sun_shadows / water_reflections / color_grade matrix (all off, each alone, all on), repeated changes/relaunches, area/interior transitions, pause/resume and restart; no fallback or stale-state failures. |
| MA-003 | [DEBT] | Matched baseline-vs-default captures proving the no-new-settings default is indistinguishable from pre-change behavior (BM-005), with environment details. |
| MA-004 | [DEBT] | Capture all-off profile and separate fallback reference under matched conditions; compare and document differences from baseline. |
| MA-005 | [DEBT] | Complete PILOT-12 (§20.8: four scenes × 12:00/19:00/01:00, clear), with baseline and required toggle variants; stable camera per scene and a plan to scale to 20×3. Placeholder coordinates remain `verified:false` until confirmed in runtime; record that evidence as `[RUNTIME-DEBT]`. |
| MA-006 | [DEBT] | Review a complete per-capture manifest: backend, commit, resolution, GPU/driver, hour, weather, profile and image/file identifiers. GL vendor/renderer/version are present in the tool manifest; target driver identity remains runtime evidence. |
| MA-007 | [DEBT] | Run existing atmosphere, sun-shadow and shader tests on the runnable target build; attach actual runtime logs/results. |
| MA-008 | [DEBT] | Deliver M0 report separating confirmed/unconfirmed findings, per-pass GPU/CPU timings, and a deferred/G-Buffer vs RT decision grounded in live evidence. |
| MA-009 | [DEBT] | Complete image/FPS acceptance on a clean committed tree with runnable Windows GL3 build and agreed target machine; include environment record and sign-off. |

Do not change any row to `[DONE]` from source inspection, unit tests, syntax checks, or CI compilation alone. M0 runtime acceptance remains open.

## 9.2 — M5a ACES-fitted tonemap

**Source implementation:** `VC2V-M5A-001` — canonical source commit `a7e8d46f0e480863555fe8c7195ae669a30e5e0f`. **Report:** `VC2V-M5A-REPORT-001` (this commit; resulting ID is indexed in the follow-up accepted-hash entry). The full existing M0-DEBT register above is retained; no MA-001…MA-009 status is changed. M2A-DEBT-01 remains closed at source level, while M1B-DEBT-01, M2B-DEBT-01 and M3A-DEBT-01 remain open as previously recorded.

**Delivered:** `config/tonemap_aces.ini` owns all M5a settings in the single `[tonemap_aces]` section. `enabled=off` is the default. The strict loader rejects missing/duplicate/unknown/malformed/non-finite/out-of-range entries and falls back to disabled defaults. The curve choice and derivation are documented in `docs/vc2v-m5a-tonemap.md`; it uses the Narkowicz ACES rational approximation, normalized around `pivot=0.18`, with daytime shoulder scale 1.0, `night_shoulder=0.2` (20% softer night input scale), highlight desaturation start 4.0, white transition 16.0, and HDR clamp 16.0. Its mathematical asymptotes are approximately 0.697 by day and 0.908 at night. A dedicated GL3 fullscreen shader pass is wired after scene/postFX and motion blur, before later UI rendering. The pre-existing color-filter shader is unchanged. The pass is skipped when disabled, and an OFF selector `memcmp` test verifies original values are returned without modification.

**Important pipeline limit / M5A-DEBT-01:** current CPostFX camera/intermediate rasters are RGBA8 and relevant upstream shader operations clamp to `[0,1]`. The new pass cannot recover HDR values already clipped and therefore cannot receive input above 1.0; consequently runtime highlight desaturation above 4.0 is not demonstrated and will not activate on the current LDR input. No linear-HDR scene target was added. Keep M5A-DEBT-01 open until the upstream HDR target is available and target-runtime checks establish the >4 highlight rolloff, scene/UI ordering and visual result. The ACES operator's finite HDR-domain behavior is covered only by source/unit tests; no runtime or visual acceptance is claimed.

**Night handling:** current hour comes from `CClock::GetHours()`; the configured night shoulder multiplier is applied from 20:00 through 05:59. This uses the M1a clock domain but not the physical-light table, whose `Evaluate` method supplies lighting samples rather than a tone-curve schedule. No dawn/dusk blend is asserted.

**Verification:** standalone C++11 `gl3_aces_tonemap_tests` passed, covering pivot preservation, monotonic finite curve output through input 100, day/night asymptote below one, highlight desaturation, strict config acceptance/rejection, and OFF value identity. `GL3ShaderTests.py`: 10 checks, 7 passed and 3 skipped (optional validators unavailable); source/embedded GLSL synchronization passed. C++11 GL3/LIBRW syntax-only checks passed for `src/extras/postfx.cpp`, `src/renderer/MBlur.cpp`, and `src/core/re3.cpp`; the pre-existing `offsetof` warning in `re3.cpp` remains. `git diff --check` passed. No full game build, GL driver/runtime shader confirmation, visual comparison, or performance result is claimed.

**M5A-DEBT-01 — [PIPELINE/RUNTIME-DEBT]:** introduce or identify a linear floating-point HDR scene target upstream of this pass, verify values above 4.0 reach the operator, and confirm highlight desaturation/white rolloff plus scene-before-UI ordering in the target runtime. Do not close from unit/syntax checks alone.

## 9.2 — M5c GL3 RGBA16F scene target

**Implementation:** `VC2V-M5C-001` — canonical source `7e4e8525da30b564008c97356e24ff67a5ebf956`. **Report:** `VC2V-M5C-REPORT-001` (this commit; indexed inside this report commit as `This commit`, per the report-hash contract). No separate hash-index commit is created. The existing full M0-DEBT register is retained above and repeated statuses below; M2A-DEBT-01 remains `[CLOSED — SOURCE]`.

**Delivered:** `config/hdr_target.ini` contains the sole `[hdr_target]` section with `enabled=off` by default. Its parser is strict and fails safe to OFF on missing, duplicate, malformed, or unknown entries. On the GL3 path, `CPostFX::PrepareHDRCamera` probes actual RGBA16F framebuffer completeness at the active camera dimensions, creates an RGBA16F camera texture, and routes the main scene to it. The GL3 raster backend now supports `C16F` as `GL_RGBA16F`/`GL_HALF_FLOAT`; the camera-texture constructor checks FBO completeness and fails allocation cleanly. When capability or allocation fails, R-058 warning is emitted and the current process latches back to the LDR camera target.

CPostFX front/back color history is allocated in FP16 while the HDR target is active. The CAMERATEXTURE-to-CAMERATEXTURE copy path uses GL3 framebuffer blits, enabling scene/history copies without an RGBA8 conversion. Existing color-filter and mobile-contrast GLSL gained an HDR-mode branch that retains positive values up to M5a's configured HDR clamp; the OFF branch retains the legacy `[0,1]` grade/clamp logic. Motion-blur parameters/equations and the independent 512×512 water-reflection target are unchanged. After motion blur, `PresentColor` copies the scene to a presentation texture, switches the camera back to its preserved LDR raster, and performs the final fullscreen output. UI and later 2D composition therefore target LDR.

**Supported mode combinations:** `hdr_target=on` with `tonemap_aces=on` sends FP16 scene values through M5a's fitted curve and highlight desaturation before LDR output. With HDR on and tonemap off, the scene/history remain FP16 but the final pass clips to `[0,1]`; this mode is intentionally valid but is not an HDR display. With both toggles off, the camera target is not switched and the final pass is not drawn. The byte-selector unit test covers the source-level OFF selection; pixel-identical runtime output is not inferred.

**Capability/runtime evidence boundary:** `GL3HDRTargetTests` covers strict configuration, a mocked supported/unsupported capability selector, both presentation combinations and OFF byte selection. The live RGBA16F probe, FBO allocation, camera raster switching, FP16 motion blur, LDR UI composition and target fallback were not executed in a game/GL driver session. `GL3ShaderTests.py` passed source/embed synchronization; optional GLSL validator/link checks remain skipped. No runtime/visual acceptance is claimed.

**Checks:** standalone C++11 `gl3_hdr_target_tests` and M5a `gl3_aces_tonemap_tests` passed. C++11 GL3/LIBRW syntax-only checks passed for `src/extras/postfx.cpp`, `src/renderer/MBlur.cpp`, `src/renderer/Renderer.cpp`, `src/core/re3.cpp`, `src/core/main.cpp`, `vendor/librw/src/gl/gl3raster.cpp`, `vendor/librw/src/gl/gl3device.cpp`, and `vendor/librw/src/raster.cpp`, using the canonical GLFW include setup. Existing `offsetof` and string-literal warnings remain unrelated. `GL3ShaderTests.py`: 10 checks, 7 passed and 3 skipped (optional validators unavailable). `git diff --check` passed.

### M0 and milestone debt register (maintained)

M0 remains open: source/unit/syntax evidence does not close runtime criteria. Close MA-001…MA-009 together only during the agreed runnable Windows GL3 runtime session. M1B-DEBT-01 source portion remains closed by M1c source acceptance; runtime evidence is open. M2B-DEBT-01 and M3A-DEBT-01 remain open. M2A-DEBT-01 remains closed at source level. M5A-DEBT-01 remains open, now requiring `hdr_target.enabled=on` plus runtime confirmation that >4.0 FP16 values survive the scene path and visibly desaturate/roll off under `tonemap_aces.enabled=on`. New M5C-DEBT-01 remains open for runtime FP16-target and motion-blur compatibility confirmation.

| ID | Status | Closure condition / required evidence |
|---|---|---|
| M1B-DEBT-01 | [RUNTIME-DEBT] | Source portion closed by M1c acceptance. Confirm four cascades, snapping, bias and cadence in the agreed M0 runtime session with MA-002/MA-004. |
| M2A-DEBT-01 | [CLOSED — SOURCE] | M2b source acceptance closed the mapping scaffold/config single-source requirements. This is not runtime map-point identity acceptance. |
| M2B-DEBT-01 | [RUNTIME-DEBT] | Confirm LT-ID ↔ map-point associations; all current bindings remain `verified=false`. |
| M3A-DEBT-01 | [RUNTIME-DEBT] | Confirm off-frame byte identity and SSR reflections in the target runtime session. |
| M5A-DEBT-01 | [PIPELINE/RUNTIME-DEBT] | **Updated condition:** with `hdr_target.enabled=on` and `tonemap_aces.enabled=on`, verify FP16 scene values above 4.0 reach the M5a shader and visibly desaturate/roll off on the target runtime. Keep open until then. |
| M5C-DEBT-01 | [RUNTIME-DEBT] | Confirm RGBA16F scene rendering, FP16 CPostFX/motion-blur history compatibility, HDR-to-LDR presentation, fallback behavior and UI-after-tonemap ordering in the target runtime session. |
| MA-001 | [DEBT] | Record baseline FPS/timings on the fixed target build/machine with backend, environment and methodology. |
| MA-002 | [DEBT] | Run the independent sky/shadows/reflections/color-grade toggle matrix, transitions, pause/resume and restarts; confirm no stale state or fallback failures. |
| MA-003 | [DEBT] | Matched baseline/default captures proving no-new-settings behavior is indistinguishable from pre-change behavior. |
| MA-004 | [DEBT] | Capture all-off and fallback references under matched conditions and compare with baseline. |
| MA-005 | [DEBT] | Complete PILOT-12 (§20.8) with baseline and required variants, stable cameras, manifests, then plan scale-up to 20×3. |
| MA-006 | [DEBT] | Review complete per-capture backend/build/resolution/GPU/driver/hour/weather/profile/image manifest. |
| MA-007 | [DEBT] | Run atmosphere, sun-shadow and shader tests on the runnable target build and attach runtime logs. |
| MA-008 | [DEBT] | Provide per-pass GPU/CPU timings and a deferred/G-buffer vs RT decision based on live evidence. |
| MA-009 | [DEBT] | Complete image/FPS acceptance on a clean committed tree and obtain target-machine sign-off. |

No row above is closed by this source-only work. Runtime/visual acceptance remains separate.

## 9.2 — M5b HDR-threshold bloom / M5B-002 gap closure

**Canonical accepted snapshot:** `VC2V-M5B-001` source `c625514a95609b1ced3532d9aa453f288e488cf7`; `VC2V-M5B-REPORT-001` report `b13ac9338370ec54030d99d8a0b65d775e1e897e`. The user accepted these as the M5b source snapshot with the implementation gap explicitly blocking post-stack continuation.

**Gap closure:** `VC2V-M5B-002` source `08df7100047252c2f40deec1978342ae3f5aa55c`; `VC2V-M5B-REPORT-002` (this commit; accepted-hashes updated in this REPORT commit; no separate index commit). **M5B-IMPLEMENTATION-GAP-01 — CLOSED (source implementation).** This closes the literal mip-target / separable-pass implementation gap at source level, not GL runtime or visual acceptance.

**Delivered path:** `config/bloom.ini` remains the DF-001 single-source strict configuration, OFF by default, threshold 1.2, five configurable weights and `night_multiplier`. The existing threshold/knee behavior is unchanged. If bloom is enabled while `hdr_target.enabled=off`, startup warns R-059 and bloom remains an explicit no-op; runtime HDR unavailability also keeps it off, with no LDR fallback. The full-resolution 5-radius approximation was removed from `acesTonemap.frag` rather than retained behind a flag.

The GL3 implementation now thresholds into FP16 level 1 at half the live HDR scene dimensions. Four more FP16 levels downsample by half through 1/32. Each level runs a horizontal then vertical five-tap Gaussian pass with normalized `[1,4,6,4,1]/16` weights. The five results are linearly sampled/upscaled and accumulated with configured weights into a full-resolution FP16 pre-tonemap composite; the ACES presentation shader samples that composite. Allocation failure warns R-060 and falls back to the unbloomed HDR scene for that frame. Night multiplier uses the existing game-clock interval 20:00–05:59. Motion-blur source/equations were not edited. With bloom OFF, the pyramid is not allocated/run and ACES receives the existing scene-history raster directly; unit byte-selection checks remain in place, but target-runtime image-byte identity is not claimed.

**Tests and syntax:** standalone C++11 `GL3BloomTests`, `GL3AcesTonemapTests`, and `GL3HDRTargetTests` passed. Bloom tests cover 1.19/1.2→0, 1.21→positive and knee continuity; 1920×1080 and 1024 mip dimensions through 1/32; synthetic impulse-kernel variance rising monotonically by level; normalized X and Y pass sums; dependency/no-op; strict config and OFF byte selection. `GL3ShaderTests.py` passed source/embed parity and completed 10 tests with 3 optional external GLSL validators skipped. C++11 GL3/LIBRW syntax-only checks passed for `src/extras/postfx.cpp`, `src/renderer/MBlur.cpp`, and `src/core/re3.cpp`. SDL2 public headers under `third_party/sdl2/include` were added solely for syntax parsing; `third_party/sdl2/README.syntax-check.md` explicitly says they are not for project build or linking. `re3.cpp` retains the pre-existing conditional `offsetof` warning. `git diff --check` passed.

**Runtime boundary:** no game/GL runtime, target-device shader compilation, actual FBO allocation exercise, rendered-frame OFF byte comparison, visual-quality review, or performance measurement was run. M5B-IMPLEMENTATION-GAP-01 is closed based on the delivered source topology and unit/syntax evidence only; runtime acceptance remains distinct. The existing content limitation also remains: HDR values above 1.2 are currently uncommon because M1a physical-light and emissive paths do not yet create widespread bright pixels. Bloom is presently about mechanism correctness and should become more visible with later M2 sources/emissive masks; this is an implementation-stage property, not a debt. TC-18 remains later scope, not a debt.

### M0 and milestone debt register (retained after M5B-002)

M0 remains open: source/unit/syntax evidence does not close runtime criteria. Close MA-001…MA-009 together only during the agreed runnable Windows GL3 runtime session. M1B-DEBT-01 source portion remains closed by M1c source acceptance; runtime evidence is open. M2B-DEBT-01 and M3A-DEBT-01 remain open. M2A-DEBT-01 remains closed at source level. M5A-DEBT-01 remains open for target-runtime proof that >4.0 FP16 values survive and visibly desaturate/roll off. M5C-DEBT-01 remains open for runtime FP16-target, motion-blur compatibility, presentation/fallback and UI ordering.

| ID | Status | Closure condition / required evidence |
|---|---|---|
| M1B-DEBT-01 | [RUNTIME-DEBT] | Source portion closed by M1c acceptance. Confirm four cascades, snapping, bias and cadence in the agreed M0 runtime session with MA-002/MA-004. |
| M2A-DEBT-01 | [CLOSED — SOURCE] | M2b source acceptance closed mapping scaffold/config single-source requirements. This is not runtime map-point identity acceptance. |
| M2B-DEBT-01 | [RUNTIME-DEBT] | Confirm LT-ID ↔ map-point associations; all current bindings remain `verified=false`. |
| M3A-DEBT-01 | [RUNTIME-DEBT] | Confirm off-frame byte identity and SSR reflections in the target runtime session. |
| M5A-DEBT-01 | [PIPELINE/RUNTIME-DEBT] | With `hdr_target.enabled=on` and `tonemap_aces.enabled=on`, verify FP16 scene values above 4.0 reach M5a and visibly desaturate/roll off. |
| M5C-DEBT-01 | [RUNTIME-DEBT] | Confirm RGBA16F scene rendering, FP16 CPostFX/motion-blur history, HDR-to-LDR presentation, fallback and UI-after-tonemap ordering in target runtime. |
| MA-001 | [DEBT] | Record baseline FPS/timings on the fixed target build/machine with backend, environment and methodology. |
| MA-002 | [DEBT] | Run the independent sky/shadows/reflections/color-grade toggle matrix, transitions, pause/resume and restarts; confirm no stale state or fallback failures. |
| MA-003 | [DEBT] | Matched baseline/default captures proving no-new-settings behavior is indistinguishable from pre-change behavior. |
| MA-004 | [DEBT] | Capture all-off and fallback references under matched conditions and compare with baseline. |
| MA-005 | [DEBT] | Complete PILOT-12 (§20.8) with baseline and required variants, stable cameras, manifests, then plan scale-up to 20×3. |
| MA-006 | [DEBT] | Review complete per-capture backend/build/resolution/GPU/driver/hour/weather/profile/image manifest. |
| MA-007 | [DEBT] | Run atmosphere, sun-shadow and shader tests on the runnable target build and attach runtime logs. |
| MA-008 | [DEBT] | Provide per-pass GPU/CPU timings and a deferred/G-buffer vs RT decision based on live evidence. |
| MA-009 | [DEBT] | Complete image/FPS acceptance on a clean committed tree and obtain target-machine sign-off. |

The complete MA-001…MA-009 register and the preceding milestone debt entries remain retained above; no runtime debt is closed by M5B-002. M2A-DEBT-01 remains closed. M5B-IMPLEMENTATION-GAP-01 is closed at source level only, as documented above.

## 9.2 — M3b car-paint types

**Source commit:** `d9aa405070814f0a8c209ff7cf9afda1af67b6b8` (`VC2V-M3B-001`). **Report commit:** `VC2V-M3B-REPORT-001` (self-referenced as `This commit` in the accepted-hash registry). Status is source/unit/syntax checked only; no runtime or visual acceptance is claimed.

**Delivered:** the canonical eight-type table and implementation decisions are retained in `DECISIONS.md` (M3b source data locked for task 14). `config/carpaint_types.ini` carries the eight types, flake intensity/scale, base metallic/F0, clearcoat and roughness values from §6.2–6.4. Config parsing validates required fields, supported values/ranges, duplicate keys/sections and matte/chrome constraints. Invalid/missing type config selects the embedded table, logs R-046 and forces default OFF. `config/carpaint_override.ini` is the model-ID/type/verified mapping; it currently has no verified rows. Unverified placeholders and unknown IDs resolve to `solid`; unknown model IDs log R-061. The body color continues to come from live VC palette-applied material color, not config. Model type descriptors and live material palette bytes are cached across draws.

The existing vehicle GL3 shader path receives three registered carpaint uniforms. Procedural cell noise perturbs the body normal without texture sampling or bilinear interpolation; grazing multiplier follows the supplied formula. Modern BRDF, legacy and mobile paths receive carpaint material response. Clearcoat is a second direct-light GGX lobe with F0 0.04 and per-type roughness, layered using Fresnel energy weighting. RT/SSR/cubemap response stays deferred under §6.4. Since the requested separate direct GGX lobe is implemented, `M3B-DEBT-01` was not opened. The shader's configured millimetre flake scale is currently mapped in UV coordinates; per-model physical UV calibration was not available and has not been runtime-verified.

**Checks:** standalone C++11 `gl3_carpaint_tests` compiled with `-Wall -Wextra -pedantic` and passed. Coverage includes loading the actual config files, all eight parsed canonical records, duplicate and range rejection, verified/placeholder/unknown override fallback, repeatable hash-grid value for fixed UV+seed, Fresnel/F0 and clearcoat bounds, and OFF byte-selector identity. `GL3ShaderTests.py` ran 10 tests: source/embed parity passed; 3 linked-validator checks were skipped because an external GLSL validator is unavailable. `src/extras/custompipes_gl.cpp` passed C++11 GL3 syntax-only parsing with the repository GLFW header and a temporary empty skeleton shim; a pre-existing `offsetof` warning in `AnimBlendAssociation.h` remained. No link/build or GPU shader compile was performed. The OFF byte-selector test is not a rendered-frame transport comparison.

**Retained debt status:** the complete M0 `MA-001…MA-009` [DEBT] register remains open as listed in the earlier M0 register: baseline timing; toggle/transition/restart matrix; matched baseline behavior; all-off/fallback reference captures; PILOT-12 capture set; full capture manifests; target-build test/log run; pass timings and deferred/G-buffer vs RT decision; and clean-tree target sign-off. `M1B-DEBT-01`, `M2B-DEBT-01`, `M3A-DEBT-01`, `M5A-DEBT-01`, and `M5C-DEBT-01` remain open with their recorded runtime/pipeline closure criteria. `M2A-DEBT-01` remains **CLOSED — SOURCE**. `M5B-IMPLEMENTATION-GAP-01` remains **CLOSED — SOURCE** after M5B-002; target runtime/visual checks remain distinct. No runtime debt is closed by M3b.

## 9.2 — M2c emissive masks

**Source commit:** `da3c213b800e9b2b9c6f1ac1e89b6b45fd3edb4f` (`VC2V-M2C-001`). **Report commit:** `71ea154` (`VC2V-M2C-REPORT-001`, customer-confirmed short hash; full commit object is unavailable in this grafted checkout). M2c is source/unit/syntax checked only; no runtime, visual, or GL-driver acceptance is claimed.

**Workspace reset note:** the current local checkout arrived grafted at `ea8d135c2293259488bd96e59f29cb064ec7dbdf`; previously reported objects including M3b's `d9aa405`/`666cdd0` were absent from the local object database. The preserved cumulative working tree was rebuilt as the M2c source snapshot `da3c213b800e9b2b9c6f1ac1e89b6b45fd3edb4f`; the customer-accepted M3b hashes remain recorded verbatim in the report registry as externally canonical, and the customer chat remains the authoritative registry. No claim is made that unavailable commit objects are local ancestors of this snapshot.

**Delivered:** `config/emissive_masks.ini` contains exactly eight canonical rows with base HDR intensities 8.0, 9.0, 6.0, 8.5, 3.0, 4.0, 7.0 and 10.0; schedule class and day floors match the task data. All match-TXD/texture values are explicit placeholders with `verified=false`, so no unverified VC art is selected. Texture art supplies color; no RGB override is introduced. `GL3EmissiveMasks.h` validates the strict config shape/fields/values, rejects duplicate IDs/fields, resolves only verified exact case-insensitive TXD+texture keys, samples M1a's 24-key neon/window schedule with hourly interpolation, applies the windows floor, optionally multiplies the M4b district window/neon factor, and clamps to HDR 16.0. Billboard LED remains static. A TXD dictionary lookup in `CTxdStore` lets the renderer compare the actual texture dictionary name and texture name.

A managed per-material `u_emissiveMask` carries enable and HDR strength into the shared GL3 fragment header. The contribution is added to linear HDR before the calling shader's tonemap, using sampled texture albedo as its color. Material loops reset the managed uniform so it cannot leak to later vehicle/world materials. `enabled=off` is the default; missing/invalid config logs R-046 and stays disabled. The source-level bloom closure test feeds emissive 8.0 into extraction with threshold 1.2 and expects a positive result; no live FP16 FBO/bloom-tail execution is claimed.

**Checks:** `gl3_emissive_masks_tests` and `gl3_carpaint_tests` compiled directly with C++11 and passed. Emissive coverage includes actual eight-row config values, validation/duplicates, placeholder matching, 07:00/08:00 and 19:00/20:00 schedule boundaries plus interpolants, windows day floor, HDR clamp, M4b wave on/off and morning reverse phase ordering, OFF byte-selector equality, and bloom extraction for 8.0 > 1.2. `GL3ShaderTests.py` ran 10 tests: parity/static checks passed and 3 optional external-validator links were skipped because no GLSL validator is installed. C++11 GL3 syntax-only checks passed for `src/extras/custompipes_gl.cpp` and `src/rw/TxdStore.cpp`, using GLFW headers and the permanent `tools/syntax-check-shims/skeleton.h` before vendored skeleton includes. The shim suppresses a pre-existing vendor `bool32` ambiguity; it is syntax-only and must not be used for builds or linking. The pre-existing `offsetof` warning in `AnimBlendAssociation.h` remains, as does a formatting warning in the prior M4b header. `git diff --check` passed. No full build, GL-driver shader compile, TXD binding verification, visual calibration, runtime OFF frame-byte comparison, or performance measurement was run.

### Current debt register (all statuses preserved)

- **M0-DEBT MA-001 — [DEBT]:** record baseline FPS/timings on the fixed target build/machine with backend, environment and methodology.
- **M0-DEBT MA-002 — [DEBT]:** run the independent sky/shadows/reflections/color-grade toggle matrix, transitions, pause/resume and restarts; confirm no stale state or fallback failures.
- **M0-DEBT MA-003 — [DEBT]:** matched baseline/default captures proving no-new-settings behavior is indistinguishable from pre-change behavior.
- **M0-DEBT MA-004 — [DEBT]:** capture all-off and fallback references under matched conditions and compare with baseline.
- **M0-DEBT MA-005 — [DEBT]:** complete PILOT-12 (§20.8) with baseline and required variants, stable cameras, manifests, then plan scale-up to 20×3.
- **M0-DEBT MA-006 — [DEBT]:** review complete per-capture backend/build/resolution/GPU/driver/hour/weather/profile/image manifest.
- **M0-DEBT MA-007 — [DEBT]:** run atmosphere, sun-shadow and shader tests on the runnable target build and attach runtime logs.
- **M0-DEBT MA-008 — [DEBT]:** provide per-pass GPU/CPU timings and a deferred/G-buffer vs RT decision based on live evidence.
- **M0-DEBT MA-009 — [DEBT]:** complete image/FPS acceptance on a clean committed tree and obtain target-machine sign-off.
- **M1B-DEBT-01 — [RUNTIME-DEBT]:** confirm all four cascades, snapping, bias and cadence in the runtime session together with MA-002/MA-004; source portion remains closed by M1c acceptance.
- **M2B-DEBT-01 — [RUNTIME-DEBT]:** confirm LT-ID ↔ map-point identity; current bindings remain `verified=false` and do not apply catalog lux/temperature/radius to live emitters.
- **M3A-DEBT-01 — [RUNTIME-DEBT]:** confirm off-frame byte identity and SSR reflections in target runtime.
- **M3B-DEBT-01 — [RUNTIME-DEBT] (customer decision after M3b acceptance):** calibrate flake scale per model UV and visually verify all eight paint types in runtime. The complete separate direct GGX clearcoat lobe is implemented; this debt is not a lobe approximation.
- **M2C-DEBT-01 — [RUNTIME-DEBT]:** bind placeholder M2c match keys to actual VC TXDs/textures with verified status and visually calibrate emissive intensities in runtime.
- **M5A-DEBT-01 — [PIPELINE/RUNTIME-DEBT]:** with `hdr_target.enabled=on` and `tonemap_aces.enabled=on`, verify that scene values above 4.0 survive and visibly desaturate/roll off.
- **M5C-DEBT-01 — [RUNTIME-DEBT]:** confirm RGBA16F scene rendering, FP16 CPostFX/motion-blur history compatibility, HDR-to-LDR presentation/fallback, and UI-after-tonemap ordering.
- **M2A-DEBT-01 — CLOSED (source):** LT mapping scaffold, all 40 placeholder bindings, `verified=false`, and single-source `max_active` requirements are present; runtime point identity remains open under M2B-DEBT-01.
- **M5B-IMPLEMENTATION-GAP-01 — CLOSED (source after M5B-002):** source gap closed; target-runtime/visual verification remains separate.

All listed runtime and pipeline debts remain open. M2c is accepted per customer-canonical source/report hashes `da3c213` / `71ea154`; those objects are not local ancestors in this grafted checkout. M2A-DEBT-01 and M5B-IMPLEMENTATION-GAP-01 remain source-closed; M3B-DEBT-01 and M2C-DEBT-01 remain open.

## 9.3 — M3c world wetness and vehicle droplets

**Source commit:** `d6a5bad92fe0cdfb00f351c96a4e399d7045b75a` (`VC2V-M3C-001`). **Report commit:** `VC2V-M3C-REPORT-001` (self-reference recorded as `This commit` in the accepted-hash registry). This checkout is grafted at `ea8d135c2293259488bd96e59f29cb064ec7dbdf`; earlier accepted milestone objects are not asserted as local ancestors. The task changes are source/unit checked only; no runtime or visual acceptance is claimed.

**Delivered:** `config/wetness.ini` is strict and OFF by default. The read-only CWeather frame path blends rate endpoints using existing old/new weather interpolation, scales positive growth by the engine-interpolated rain intensity, clamps accumulated world wetness, and forwards zero wetness/rain to GL3 when disabled. The wet BRDF path applies configured roughness reduction, a wet F0 floor target and diffuse-to-specular budget transfer; zero wetness bypasses its transform. Per-surface helper clamps verified masks, while missing/unverified placeholder masks use global fallback 1.0. No real mask art is marked verified. Vehicle paint layer 6 is rain-only deterministic 2 mm hashed UV droplet detail with normal variation; zero rain yields no layer or suspended droplets.

**Tests/checks:** standalone C++11 `GL3WetnessTests.cpp` passed with `-Wall -Wextra -pedantic`: rain/storm/clear/cloudy rates and interpolation; accumulation/drying/clamp behavior; scalar × drainage mask and verified=false/global fallback; roughness/F0/diffuse values at 0, 0.5 and 1; diffuse+specular non-increase; deterministic droplet noise; rain-zero layer; OFF selector identity; and config file/validation. `GL3ShaderTests.py` passed embedded-source parity and static checks (10 tests, 3 optional external-validator checks skipped). C++11 syntax-only checks passed for `vendor/librw/src/engine.cpp` and `vendor/librw/src/gl/gl3device.cpp` using the permanent syntax-only shim, GLFW/SDL headers. The attempted `Renderer.cpp` syntax check could not start because this environment lacks `d3d8.h`; no product build is claimed. `git diff --check` passed. No target runtime, GL driver compile, rendered-frame byte comparison, visual review, or performance measurement was run.

**Scope boundaries:** wet-surface SSR remains M3a water-SSR roadmap scope, not implemented here and not a debt; `ssr_wetness_gate=0.25` is configured for future integration. Planar puddles are deferred to M3d. M3C-DEBT-01 is open: `[RUNTIME-DEBT] visual calibration of growth/drying rates and drainage masks — runtime session; masks verified=false`.

### Complete retained debt register after M3c

- **M0 MA-001…MA-009 — OPEN [DEBT]:** retain the complete M0 runtime criteria above; close only together during the agreed runnable Windows GL3 runtime session. Source, unit and syntax checks do not close them.
- **M1B-DEBT-01 — [RUNTIME-DEBT]:** confirm cascades, snapping, bias and cadence with MA-002/MA-004.
- **M2B-DEBT-01 — [RUNTIME-DEBT]:** confirm LT-ID ↔ map-point identity; placeholder mappings remain `verified=false`.
- **M3A-DEBT-01 — [RUNTIME-DEBT]:** confirm off-frame byte identity and water SSR reflections in runtime.
- **M3B-DEBT-01 — [RUNTIME-DEBT]:** calibrate per-model flake UV scale and visually verify eight paint types; full separate GGX clearcoat lobe is implemented.
- **M2C-DEBT-01 — [RUNTIME-DEBT]:** bind placeholder emissive keys to real VC TXDs/textures and visually calibrate intensity.
- **M3C-DEBT-01 — [RUNTIME-DEBT]:** visual calibration of growth/drying rates and drainage masks — runtime session; masks verified=false.
- **M5A-DEBT-01 — [PIPELINE/RUNTIME-DEBT]:** verify >4.0 HDR values survive and visibly roll off with HDR target and ACES enabled.
- **M5C-DEBT-01 — [RUNTIME-DEBT]:** confirm RGBA16F rendering/history compatibility, HDR presentation/fallback, and UI ordering.
- **M2A-DEBT-01 — CLOSED (source):** catalog scaffold and 40 false placeholder bindings present; runtime identity remains M2B debt.
- **M5B-IMPLEMENTATION-GAP-01 — CLOSED (source):** literal mip-target/separable-pass source gap closed; runtime/visual evidence remains separate.

The full M0 criterion detail and previous milestone evidence remain in the retained sections above. M3c closes no runtime or visual debt.

## 9.2 — M4c cloud layers and wind

**Canonical accepted commits:** source `VC2V-M4C-001` — `160f04ba283c0c58363e821ca2293cea226ac3a1`; report `VC2V-M4C-REPORT-001` — `3051dcd949b5e4ec97f2ff0569baf3c089ffe9b9` (customer-confirmed). M4c is source/unit/syntax checked only. No runtime, GL-driver shader/FBO, visual, or performance acceptance is claimed.

**Delivered:** `config/cloud_layers.ini` has the sole `[cloud_layers]` section with `enabled=off`; the strict parser rejects malformed values, unknown/repeated sections and keys, and invalid table sizes/ranges. Config owns visual and procedural constants. Three parallax layers use cirrus at 8.0 km, cumulus at 2.5 km and stratus at 0.8 km. Cirrus coverage is 0.20, storm 0.05; cumulus/stratus use hourly interpolated bases and the eight specified weather multipliers, clamped to 1.0. Wind direction is configurable, speed is read-only from `CWeather`, and layer UV rates use 1.0/0.6/0.35 with deterministic wrapped accumulation. The GL3 `CustomSky` shader composites after sky color in both sky-phys-on and sky-phys-off paths. Three procedural 2D tiling-noise textures and their FBO work are created only while enabled; no external textures are used. Cloud top lighting uses M1a sun color/lux; bottom uses bounce ambient and a sunset-orange blend, with the smooth sunset response reaching zero at 10° sun elevation. Storm bottom darkening interpolates to 0.6; base is 0.0. Cloud resources are cleaned up. Volumetric clouds, ground shadows, and star occlusion are excluded; star occlusion remains roadmap-only and has no debt.

**Customer decision:** the 00:00/06:00/12:00/18:00 anchor schedule and the associated coverage anchor values are customer decisions from the M4c task, recorded in `DECISIONS.md` as “anchors — customer decision, M4c task”. Linear interpolation remains as specified. Visual calibration remains covered by M4C-DEBT-01.

**Checks:** standalone C++11 `GL3CloudLayersTests.cpp` passed, covering hourly/weather interpolation and table values, clamp and storm cirrus, wind relative rates and deterministic/wrapped UVs, gradient/sunset boundaries, storm darkening, config validation and OFF selector identity. `GL3ShaderTests.py` passed 10 tests with 3 optional validator skips. C++11 syntax-only GL3/LIBRW checks passed for `CustomSky.cpp` and `Renderer.cpp`; the canonical GLFW/SDL2 setup and minimal syntax-only shim limitations are documented in `tools/syntax-check-shims/README.md`. `git diff --check` passed. The syntax check is not a native D3D8 build, link, GL shader compilation, FBO/driver exercise, game runtime or visual check. The pre-existing conditional `offsetof` warning in `AnimBlendAssociation.h` remains.

**M4C-DEBT-01 — [RUNTIME-DEBT]:** visual calibration of textures/speeds/colors — runtime session. Keep open until runtime visual calibration is performed.

### Complete retained debt register after M4c

The complete M0 and milestone register is retained here explicitly; every open row stays open because source, unit, syntax and CI evidence do not close runtime debts.

| ID | Status | Required closure evidence |
|---|---|---|
| MA-001 | OPEN [DEBT] | Record baseline FPS and timings for existing systems on the fixed target machine/build, including backend, build identity, environment and methodology. |
| MA-002 | OPEN [DEBT] | Run the independent sky / sun_shadows / water_reflections / color_grade matrix (all off, each alone, all on), repeated changes/relaunches, area/interior transitions, pause/resume and restart; verify no fallback or stale-state failures. |
| MA-003 | OPEN [DEBT] | Matched baseline-vs-default captures proving no-new-settings behavior is indistinguishable from pre-change behavior, with environment details. |
| MA-004 | OPEN [DEBT] | Capture all-off profile and separate fallback reference under matched conditions and compare/document differences from baseline. |
| MA-005 | OPEN [DEBT] | Complete PILOT-12 (§20.8: four scenes × 12:00/19:00/01:00, clear), baseline and required toggle variants, stable camera per scene, then plan scale-up to 20×3; confirm placeholder viewpoints in runtime. |
| MA-006 | OPEN [DEBT] | Review a complete per-capture manifest: backend, commit, resolution, GPU/driver, hour, weather, profile and image/file identifiers. |
| MA-007 | OPEN [DEBT] | Run atmosphere, sun-shadow and shader tests on the runnable target build and attach actual runtime logs/results. |
| MA-008 | OPEN [DEBT] | Deliver the M0 report separating confirmed/unconfirmed findings, per-pass GPU/CPU timings, and a deferred/G-Buffer vs RT decision grounded in live evidence. |
| MA-009 | OPEN [DEBT] | Complete image/FPS acceptance on a clean committed tree with runnable Windows GL3 build, target machine and sign-off. |
| M1B-DEBT-01 | [RUNTIME-DEBT] | Source portion closed by M1c acceptance; confirm all four cascades, snapping, bias and cadence with MA-002/MA-004 in the M0 runtime session. |
| M2B-DEBT-01 | [RUNTIME-DEBT] | Confirm LT-ID ↔ map-point identity; current bindings remain `verified=false` and catalog lux/temperature/radius are not applied to live emitters until verified. |
| M3A-DEBT-01 | [RUNTIME-DEBT] | Confirm off-frame byte identity and SSR reflections in target runtime. |
| M3B-DEBT-01 | [RUNTIME-DEBT] | Calibrate per-model flake UV scale and visually verify all eight paint types; the separate direct GGX clearcoat lobe is implemented. |
| M2C-DEBT-01 | [RUNTIME-DEBT] | Bind placeholder emissive keys to actual VC TXDs/textures with verified status and visually calibrate intensity. |
| M3C-DEBT-01 | [RUNTIME-DEBT] | Visually calibrate wetness growth/drying rates and drainage masks; masks remain `verified=false`. |
| M4C-DEBT-01 | [RUNTIME-DEBT] | Visual calibration of cloud textures/speeds/colors in a runtime session. |
| M5A-DEBT-01 | [PIPELINE/RUNTIME-DEBT] | With `hdr_target.enabled=on` and `tonemap_aces.enabled=on`, prove >4.0 values survive to M5a and visibly desaturate/roll off. |
| M5C-DEBT-01 | [RUNTIME-DEBT] | Confirm RGBA16F scene/history and motion-blur compatibility, HDR-to-LDR presentation/fallback, and UI-after-tonemap ordering. |
| M2A-DEBT-01 | CLOSED — SOURCE | Mapping scaffold, 40 placeholder bindings and DF-001 single-source `max_active` are present; runtime map-point identity remains M2B debt. |
| M5B-IMPLEMENTATION-GAP-01 | CLOSED — SOURCE | Literal mip-target/separable-pass source gap closed; runtime/visual evidence remains separate. |

No other debt is closed by M4c.

## 9.2 — M4d physical fog and aerial perspective

**Source commit:** `VC2V-M4D-001` — `4651308cfcc64c0640c0320baeec47f332823d39`. **Report commit:** `VC2V-M4D-REPORT-001` (this commit; indexed as `This commit` in `docs/vc2v-accepted-hashes.md`). M4d is source/unit/syntax checked only. No GL-driver shader compilation, game runtime, visual or performance acceptance is claimed.

**Workspace-history note:** this active branch was provided grafted at `ea8d135c2293259488bd96e59f29cb064ec7dbdf`; the accepted M4c commit objects were not present locally. The customer-confirmed canonical M4c source/report remain `160f04b` / `3051dcd` in the accepted-hash register. The M4d source commit records the fog implementation plus the preserved current-line M4c/renderer dependencies needed in this checkout; it does not replace or rewrite those canonical M4c identifiers.

**Delivered:** `config/fog_phys.ini` contains a strict, single `[fog_phys]` section and `enabled=off`. It owns the 24 hourly haze and fog-density rows, the 00:00/12:00/23:00 fog-height anchors, eight weather haze multipliers and ground additions, wind threshold/strength, and world-distance conversion. All daily values interpolate linearly, with midnight wrap; weather parameters blend old/new weather. The integrated model is `haze_eff = haze(hour) × weather_multiplier × distance_scale`; `ground_density = (fog_density(hour) + weather_fog_add) × wind_break`; `aerial = 1-exp(-distance×haze_eff)`; `ground = ground_density×exp(-max(world_z,0)/fog_height)`; and `fogFactor = clamp(aerial + ground×(1-aerial),0,1)`. Distance is converted from game world units to kilometres using config `distance_scale=0.001`; fog height remains in world units.

After 10:00, wind above the configured 5 m/s threshold attenuates the ground component through end of day by `exp(-wind_break_strength×(wind-threshold)×hours_after_10)`. The task did not provide a numeric decay strength or distance-unit conversion; config defaults `wind_break_strength=0.20` and `distance_scale=0.001` are explicit implementation defaults, not customer-supplied values. They remain candidates for visual calibration under M4D-DEBT-01.

`CRenderer::ConstructRenderList` evaluates hour, old/new weather blend and read-only `CWeather::Wind` every frame, then uploads enabled/haze/ground-density/height plus fog colour through GL3 CPU uniforms. Shared GL3 world/material and vehicle fragment paths combine physical fog visibility with the existing visibility. The sky shader itself is not fogged. With `sky_phys` enabled, fog colour uses a 16-sample azimuthal average of the configured Preetham/Perez horizon distribution, current sun elevation, weather/hour turbidity and M1a sun-lux scale. With `sky_phys` off, the colour is the existing timecycle sky-bottom horizon input. This supplies a horizon-matched source tint; matching after full sky tone/color grading still needs runtime review. The water path is unchanged/excluded. No cheap reliable interior mask is available here, so interior exclusion is roadmap scope, not a debt. Godrays and volumetric lighting remain roadmap-only.

**Checks:** standalone C++11 `GL3PhysicalFogTests.cpp` passed hourly table/interpolation and midnight wrap, all weather rows/blending, height interpolation, post-10:00 wind break, dawn ground-vs-day haze behavior, monotonic/clamped distance fog, synthetic horizon consistency, sky-unfogged contract, OFF byte identity and config validation (duplicates, unknown section/key, missing row and invalid range). `GL3CloudLayersTests.cpp` passed. `GL3ShaderTests.py` passed 10 tests with 3 optional validator skips. Two missing M5a/M5b embedded shader companions were generated temporarily from their existing shader sources for this parity run and then removed; they are not part of M4d. C++11 GL3/LIBRW syntax-only checks passed for `Renderer.cpp`, `CustomSky.cpp`, `vendor/librw/src/engine.cpp` and `vendor/librw/src/gl/gl3device.cpp`. The canonical command force-includes the empty `tools/syntax-check-shims/d3d8.h`; because `LIBRW` bypasses native D3D8 declarations, this shim needs no D3D symbols and does not validate the native D3D8 backend. `git diff --check` passed. The existing conditional `offsetof` warning in `AnimBlendAssociation.h` remains.

**M4D-DEBT-01 — [RUNTIME-DEBT]:** визуальная калибровка плотностей/цветов/видимости — runtime-сеанс.

### Complete retained M0 and milestone debt register after M4d

M0 remains open; no source/unit/syntax/CI evidence closes an MA row. All closure conditions remain the runtime evidence listed below. M2A-DEBT-01 and M5B-IMPLEMENTATION-GAP-01 remain closed at source level only.

| ID | Status | Required closure evidence |
|---|---|---|
| MA-001 | OPEN [DEBT] | Record baseline FPS/timings on the fixed target build/machine, including backend, build identity, environment and methodology. |
| MA-002 | OPEN [DEBT] | Exercise independent sky / sun_shadows / water_reflections / color_grade matrix (all off, each alone, all on), repeated changes/relaunches, transitions, pause/resume and restart; confirm no stale state or fallback failures. |
| MA-003 | OPEN [DEBT] | Matched baseline/default captures proving default behavior is indistinguishable from pre-change behavior, with environment details. |
| MA-004 | OPEN [DEBT] | Matched all-off and fallback reference captures, compared and documented against baseline. |
| MA-005 | OPEN [DEBT] | Complete PILOT-12 (§20.8: four scenes × 12:00/19:00/01:00, clear), required variants and stable cameras; confirm placeholder viewpoints and plan 20×3 scale-up. |
| MA-006 | OPEN [DEBT] | Review complete per-capture backend/build/resolution/GPU/driver/hour/weather/profile/image manifest. |
| MA-007 | OPEN [DEBT] | Run atmosphere, sun-shadow and shader tests on the runnable target build and attach actual runtime logs/results. |
| MA-008 | OPEN [DEBT] | Report confirmed/unconfirmed findings, per-pass GPU/CPU timings, and deferred/G-Buffer vs RT decision grounded in live evidence. |
| MA-009 | OPEN [DEBT] | Complete image/FPS acceptance on a clean committed tree with runnable Windows GL3 build and target-machine sign-off. |
| M1B-DEBT-01 | [RUNTIME-DEBT] | Source portion closed by M1c acceptance; confirm all cascades, snapping, bias and cadence with MA-002/MA-004 in M0 runtime. |
| M2B-DEBT-01 | [RUNTIME-DEBT] | Confirm LT-ID ↔ map-point identity; placeholders remain `verified=false` until verified. |
| M3A-DEBT-01 | [RUNTIME-DEBT] | Confirm off-frame byte identity and SSR reflections in target runtime. |
| M3B-DEBT-01 | [RUNTIME-DEBT] | Calibrate per-model flake UV scale and visually verify all eight paint types; separate GGX clearcoat lobe is implemented. |
| M2C-DEBT-01 | [RUNTIME-DEBT] | Bind placeholder emissive keys to real VC TXDs/textures with verified status and visually calibrate intensity. |
| M3C-DEBT-01 | [RUNTIME-DEBT] | Visually calibrate wetness growth/drying rates and drainage masks; masks remain `verified=false`. |
| M4C-DEBT-01 | [RUNTIME-DEBT] | Visual calibration of cloud textures/speeds/colors in a runtime session. |
| M4D-DEBT-01 | [RUNTIME-DEBT] | Visual calibration of fog densities/colors/visibility in a runtime session. |
| M5A-DEBT-01 | [PIPELINE/RUNTIME-DEBT] | With HDR target and ACES on, prove >4.0 values survive and visibly desaturate/roll off. |
| M5C-DEBT-01 | [RUNTIME-DEBT] | Confirm RGBA16F scene/history and motion-blur compatibility, HDR-to-LDR presentation/fallback, and UI-after-tonemap ordering. |
| M5D-DEBT-01 | [RUNTIME-DEBT] | Calibrate configured LUT curve strength and `neon_protect_threshold` in target runtime; source/unit/syntax checks do not close visual calibration. |
| M5E-DEBT-01 | [RUNTIME-DEBT] | Визуальная калибровка сил эффектов — runtime-сеанс. |
| M2A-DEBT-01 | CLOSED — SOURCE | Mapping scaffold, 40 placeholder bindings and DF-001 single-source `max_active` are present; runtime identity remains M2B debt. |
| M5B-IMPLEMENTATION-GAP-01 | CLOSED — SOURCE | Literal mip-target/separable-pass source gap closed; runtime/visual evidence remains separate. |

## 9.2 — M5d procedural LUT color grading

**Source commit:** `VC2V-M5D-001` — `6b4f22ec305db1938a118f1cb7ca472c5d453fbc`. **Report commit:** `VC2V-M5D-REPORT-001` (this commit; indexed as `This commit` in `docs/vc2v-accepted-hashes.md`). The source is unit/syntax checked only; no runtime, visual, driver-shader, or performance acceptance is claimed. M0 remains open and every earlier open debt above remains open; M2A-DEBT-01 and M5B-IMPLEMENTATION-GAP-01 remain CLOSED — SOURCE.

**Delivered:** strict `[lut_grade]` parsing and all profile values are owned by `config/lut_grade.ini`; `enabled=off`, `transition_sec=2.0`, `neon_protect_threshold=1.5`. The renderer generates exactly five 32³ canonical linear-grid LUTs only on enabled use, uploads them as reusable linear FP16 3D textures, and does not load external texture assets. Each LUT applies configured tone curve → midpoint temperature shift → blue-shadow lift → saturation → contrast. Day is identity; sunset/night/rain/storm values match the task. Rain/storm selection has priority over time category. Otherwise sunset is selected only for 17:30≤time<20:30 and strict −6°<sun elevation<10°, night is selected before 06:00 or from 20:30 onward, and day otherwise. Weather transition chooses the old/new weather at the existing 0.5 interpolation boundary. Category changes use a deterministic normalized elapsed-time blend; a stable category uses a single 3D lookup. Grading runs in the existing final pass after ACES/LDR conversion and before the caller renders UI. Neon protection uses the original FP16 source peak before tonemapping and restores source LDR chroma range around the graded luminance for protected rain/storm endpoints; it does not bypass the whole look. With LUT disabled alone, it does not allocate textures or request a presentation pass; other independently enabled presentation features retain their existing path.

**DF-001 / implementation parameters:** all user-configurable numeric look and scheduling values are in the INI. `docs/vc2v-m5d-lut.md` records the fixed implementation details (4× midpoint temperature modulation, Rec.709 luma, 32-cube addressing, validation bounds) and the 06:00 day/night boundary rather than duplicating them as profile-strength controls. The user-specified sunset time/elevation limits are explicitly retained.

**Tests/checks:** `GL3LUTGradeTests.cpp` compiled with `g++ -std=c++11 -Wall -Wextra -pedantic` and passed, covering generation of all five cubes, day identity/midrange tolerance and dark/bright neutrality, independent channel monotonicity, weather priority, exact sunset/elevation boundary behavior, deterministic transitions, neon threshold/chroma handling, OFF byte-preserving selection, and invalid/duplicate/missing config. `GL3HDRTargetTests.cpp` passed the LUT-only presentation selection checks. `python3 tools/run_gl3_shader_tests.py` ran 10 tests: passed, 3 optional validator/link checks skipped because those external tools are unavailable; the retained ACES shader embed matched its source. C++11 GL3/LIBRW syntax-only checks passed for `src/extras/postfx.cpp` and `src/core/re3.cpp` using the documented stable shims; `re3.cpp` emitted only the known conditional `offsetof` warning. `git diff --check` and Python byte-compilation of the embed-recovery wrapper passed. No full CMake suite, game/GL driver build, runtime presentation, or pixel-level OFF comparison is claimed.

**M5D-DEBT-01 — [RUNTIME-DEBT]:** visually calibrate LUT curve strength and `neon_protect_threshold` in the target runtime. Keep open until reviewed runtime captures establish category appearance and neon visibility; do not infer closure from structural/unit tests.

## 9.2 — M5e final post-effects

**Source commit:** `VC2V-M5E-001` — `cfe0df43068e9058bd9001474703041b44153a57`. **Report commit:** `VC2V-M5E-REPORT-001` (this commit; accepted-hash row below uses the self-reference contract). M5e is source/unit/syntax checked only. No runtime, visual, GL-driver shader, or performance acceptance is claimed. M0 debt and MA-001…MA-009 remain open. M1B/M2B/M3A/M3B/M2C/M3C/M4C/M4D/M5A/M5C/M5D debts remain open; M2A-DEBT-01 and M5B-IMPLEMENTATION-GAP-01 remain CLOSED — SOURCE.

**Delivered:** `config/postfx_final.ini` contains the only M5e toggle, `postfx_final.enabled=off` by default, and all numeric effect controls. The strict `[postfx_final]` loader rejects missing, duplicate, unknown, malformed, non-finite, and out-of-range fields; it rejects `grain_amplitude>0.06` per X-006. With M5e enabled, the existing post-tonemap/post-LUT pass renders into a separate LDR intermediate; a single final fullscreen pass reads that intermediate and executes vignette → radial CA → animated grain → sharpen. The camera is restored to the original LDR output target before later UI rendering. With M5e disabled, no intermediate is allocated and the M5d path is unchanged.

The elliptical vignette leaves the center and 10%-radius region unchanged and reaches its configured 12% maximum at corners. CA samples opposite radial red/blue offsets, with exactly zero displacement at center and configured radial weight toward frame edges. Grain is additive with symmetric bounds around zero; its deterministic spatial hash seed is `floor(CTimer milliseconds × grain_frequency_hz / 1000)` so a paused/frozen game timer holds the same pattern. Sharpen uses a configured-radius 3×3 unsharp mask and clamps each output channel to the min/max of the local pre-sharpen neighborhood. The vignette start radius and CA pixel-offset scale were not numerically specified in the task: config records implementation defaults `vignette_start=0.65` and `ca_max_offset_px=6.0`; see `docs/vc2v-m5e-final.md`. No effects outside the requested four are included.

**X-005/UI-order evidence:** the C++ test verifies the explicit effect-stage order and inspects the actual call sequence: `CPostFX::PresentColor` precedes `Render2dStuff`, and the final shader pass follows the ACES/LUT pass. Thus CA/grain remain before UI composition.

**Tests/checks:** standalone C++11 `GL3FinalPostFXTests.cpp` passed vignette center/corner and 10%-radius behavior, CA radial weighting, frozen-time grain determinism, 24 Hz bucket boundaries, zero-centered grain distribution, sharpen step-edge local bounds, pass and UI ordering, 256-byte OFF identity, and valid/invalid/duplicate/missing config including X-006. M5d LUT and HDR-target focused tests also passed. `python3 tools/run_gl3_shader_tests.py` passed 10 checks with 3 optional validator/link checks skipped; generated shader source/embed parity passed. C++11 GL3/LIBRW syntax-only checks passed for `postfx.cpp` and `re3.cpp` with documented parser shims; `re3.cpp` retains the known conditional `offsetof` warning. `git diff --check` passed. No full CMake suite, driver shader compile, game runtime, image-byte comparison, visual acceptance, or timing measurement is claimed.

**M5E-DEBT-01 — [RUNTIME-DEBT]:** визуальная калибровка сил эффектов — runtime-сеанс.

## 9.2 — M6 SurfaceLib: PBR attributes for world materials

**Source commit:** `VC2V-M6-001` — `dba6a0d` (full source hash is in Git history). **Report commit:** `VC2V-M6-REPORT-001` (this commit; accepted-hashes updated in this REPORT commit, no separate index commit). The source change is enabled only by `surface_lib.enabled=on`; the default is OFF. No runtime, visual, or target-GPU acceptance is claimed.

**Delivered:** `config/surface_lib.ini` contains SF-01…SF-30, strictly parsed with unique IDs, roughness validation [0.02, 0.95], metal and known wet_max validation [0, 1], plus configurable session warning limit and fixed fallback SF-03. `config/surface_override.ini` contains 30 `verified=false` placeholders. The parser supports verified case-insensitive texture names, FNV-1a texture-name hashes (ASCII case-folded), and geometry flags. Only verified matches resolve to the mapped material; unknown/unverified matches use SF-03 concrete and a rate-limited R-046 warning. Missing/invalid config selects the embedded 30-row/material or placeholder copy and warns; SurfaceLib remains OFF when the main config cannot be loaded.

The GL3 world material path now supplies per-material roughness, metalness, wet_max and the two known scalar F0 values to the shared world fragment shader. Wetness is `world_wetness × drainage × wet_max(material)`: drainage uses the M3c placeholder mask only when its verified flag is true, otherwise it is 1.0. Glass with wet_max=0 stays dry; asphalt with wet_max=1 is not clamped below world wetness. F0 is not a general override: only chrome SF-22=0.95 and aluminum SF-23=0.87 are accepted, and the parser rejects other F0 values. Albedo and VC textures are not modified; no normals-from-albedo work or roadmap debt was introduced.

The canonical 05 §4.2 `dirt_color` table and complete file 03 §27 F0 table were not present in the available checkout. No `dirt_color` values were invented: fields remain empty and startup emits a bounded warning that canonical dirt colors are unavailable. Current placeholder mappings are not verified against actual map materials. Shader OFF code selects the original material values; a standalone OFF test checks byte-preserving original-buffer selection, but this is not a captured-frame pixel comparison.

**Checks:** standalone C++11 `GL3SurfaceLibTests.cpp` compiled with `-Wall -Wextra -pedantic` and passed. Coverage includes exactly 30 IDs and configured ranges, duplicate/range/F0 rejection, verified hash and geometry-flag matches, unknown fallback SF-03, warning cap, wetness arithmetic/boundaries (including zero-wetness glass and full wetness asphalt), fallback on a missing file and OFF byte-selection. Canonical GL3/LIBRW syntax-only checks passed for `Renderer.cpp`, `gl3device.cpp`, `gl3render.cpp`, `gl3skin.cpp` and `gl3matfx.cpp` using the stable shim command; only the documented pre-existing `offsetof` warning appeared. `python3 tools/run_gl3_shader_tests.py`: 10 tests, 7 passed, 3 skipped for unavailable optional validators. Shader embed synchronization and `git diff --cached --check` passed. No full game build, GL-driver compile/link, target runtime session, visual calibration, actual TXD/material verification, or rendered-frame OFF-byte comparison is claimed.

**M6-DEBT-01 — [RUNTIME-DEBT]:** привязка SF-ID к реальным материалам карты (verified) и визуальная калибровка — runtime-сеанс. M7 is announcement-only pending its detailed specification; DRT-013 keeps dirt default OFF.

### Current full debt register after M6

No source/unit/syntax check below closes a runtime or visual debt. M2A-DEBT-01 is CLOSED at source level; M5B-IMPLEMENTATION-GAP-01 is CLOSED at source level. All other listed debts remain open:

| Debt | Current status and closure evidence |
|---|---|
| M0 / MA-001…MA-009 | **OPEN [DEBT]** — retain all nine runtime criteria from the M0 register above: baseline timing; independent toggle/transition/restart matrix; matched default-vs-baseline captures; all-off/fallback references; PILOT-12 captures; complete manifests; target-build runtime logs; per-pass timings and deferred/G-buffer-vs-RT decision; clean-tree target-machine image/FPS sign-off. Close only in the agreed runnable Windows GL3 runtime session. |
| M1B-DEBT-01 | **OPEN [RUNTIME-DEBT]** — source portion closed by M1c; confirm all four cascades, snapping, bias and cadence in runtime. |
| M2A-DEBT-01 | **CLOSED — SOURCE** — mapping scaffold and the `max_active` single-source requirement accepted; does not establish runtime map-point identity. |
| M2B-DEBT-01 | **OPEN [RUNTIME-DEBT]** — verify LT-ID ↔ map-point associations; current bindings remain `verified=false`. |
| M3A-DEBT-01 | **OPEN [RUNTIME-DEBT]** — confirm off-frame byte identity and SSR reflection correctness in runtime. |
| M3B-DEBT-01 | **OPEN [RUNTIME-DEBT]** — calibrate flake scale against per-model UVs and visually verify all eight paint types. Separate direct GGX clearcoat lobe is implemented. |
| M2C-DEBT-01 | **OPEN [RUNTIME-DEBT]** — bind emissive match keys to real VC TXDs/textures with `verified=true` and visually calibrate intensities. |
| M3C-DEBT-01 | **OPEN [RUNTIME-DEBT]** — visually calibrate wetness growth/drying and verify drainage masks in runtime. |
| M4C-DEBT-01 | **OPEN [RUNTIME-DEBT]** — retain the existing M4c visual calibration debt; runtime/visual confirmation remains outstanding. |
| M4D-DEBT-01 | **OPEN [RUNTIME-DEBT]** — retain the existing M4d runtime debt; source/unit/syntax evidence does not close it. |
| M5A-DEBT-01 | **OPEN [PIPELINE/RUNTIME-DEBT]** — prove >4.0 FP16 values survive to ACES and visibly desaturate/roll off with HDR and tonemap enabled. |
| M5C-DEBT-01 | **OPEN [RUNTIME-DEBT]** — confirm RGBA16F scene/history, motion-blur compatibility, LDR presentation/fallback and UI ordering. |
| M5D-DEBT-01 | **OPEN [RUNTIME-DEBT]** — visually calibrate LUT curve strength and neon-protection threshold. |
| M5E-DEBT-01 | **OPEN [RUNTIME-DEBT]** — визуальная калибровка сил эффектов — runtime-сеанс. |
| M6-DEBT-01 | **OPEN [RUNTIME-DEBT]** — привязать SF-ID к реальным материалам карты (verified) и выполнить визуальную калибровку. |
| M5B-IMPLEMENTATION-GAP-01 | **CLOSED — SOURCE** — literal bloom pyramid/separable passes implemented by M5B-002; runtime/visual evidence remains separately governed by M5C/M5A debts. |

The canonical accepted-hash table and this report section are updated together in `VC2V-M6-REPORT-001`. M7 remains announcement-only until its specification is provided; M8 is expected after M7.

## 9.2 — M7 vehicle dirt (opt-in layers A/B)

**Canonical accepted M7 commits:** source `VC2V-M7-001` — `49a72c2540900b3dc5f30d5f03d8a69f277e34f1`; report `VC2V-M7-REPORT-001` — `7e46ecc7395375249268dfa28be212ce5be8afbf` (user-confirmed). M7 is a GL3-only, opt-in source implementation; no runtime or visual acceptance is claimed.

**M6 canonical-data follow-up:** the customer-supplied file 05 §4.2 colors have replaced the M6 empty placeholders in `config/surface_lib.ini`; all 22 provided values are exact and tested. Intentional empties remain only SF-10/11/12/18/22/23/25/26. The full F0 reference supplied for future materials and the current chrome 0.950/aluminum 0.870 lock are recorded in `DECISIONS.md`. `Renderer.cpp` no longer warns for these intentionally empty dirt fields; it still warns, rate-limited, if any other canonical row is unexpectedly empty.

**Delivered M7:** `config/dirt.ini` has strict `[dirt]` validation and `enabled=off` by default (DRT-013 remains OFF). Runtime-only `{alpha_A, alpha_B}` state is held in a map keyed by vehicle descriptor (`CVehicle*`); construction/destruction reset it, pool pruning clears despawned entries, and no save serialization was added. World tick state is not updated when the toggle is OFF.

A grows +0.004/min while moving. B grows +0.02/min only for verified SF-05 or SF-07 contact. Rain wash uses clamped M3c `CWeather::Rain` intensity: A −0.01/min, B −0.003/min, doubled while moving in rain. Both channels clamp each step to 0.35/0.70. For collision contact lookup, the M6 override parser now also accepts explicit `contact:<hex>` values for the game's `m_nSurfaceTouched`; no numeric or texture-name guess is made. The shipped M6 overrides are still all unverified placeholders, so absent further verified contact bindings the current runtime gains dust only, never mud. Unknown contact uses SF-03 `#4d4d4a` and the configured rate-limited R-046 warning.

Vehicle paint materials receive dirt uniforms through the shared M3b vehicle pipeline. The shader applies linear albedo tint toward the resolved canonical dirt color, roughness increase `+0.25*alpha_B`, F0 scaling equivalent to `lerp(F0,F0*0.6,alpha_B)`, and M3b flake intensity multiplier `1-clamp(alpha_A+alpha_B,0,1)`. When mud is present, albedo is darkened by `1-0.2*wetness_eff` using M3c wetness/drainage when available. Reflections respond through material albedo/roughness/F0; no standalone reflection attenuation hack was added. Glass, emissive fixtures and non-paint vehicle materials are excluded from the dirt tint. The current M7 implementation includes only layers A and B; C/D/F and non-uniform wheel-arch/rocker UV masks are deferred until per-vehicle atlases exist.

**Shared-pipeline note:** the active checkout carries the already-accepted M3b car-paint and M2c emissive vehicle-pipeline glue in the same `custompipes_gl.cpp`/`neoVehicle.frag` files. The M7 integration adds only dirt state/uniform application to editable paint materials; it does not add a new M2c emissive-mask or M4b lighting interaction. This shared-file context is included in the M7 source snapshot because the features use the same vehicle shader path.

**Tests and syntax:** `tests/GL3VehicleDirtTests.cpp` compiled directly with C++11 `-Wall -Wextra -pedantic` and passed: configured rates/caps, A/B growth gates, cap, rain wash while stationary/moving (×2), rain-intensity scaling, PBR outputs at alpha 0/0.35/0.7, tint interpolation, monotonic flake mute, wet darkening, despawn removal, OFF state byte comparison/output-selector memcmp, strict config validation and missing-file disabled fallback. `tests/GL3SurfaceLibTests.cpp` passed, including all 30 dirt-color slots, F0 constraints, contact binding recognized/unrecognized and SF-03 fallback. `python3 tools/run_gl3_shader_tests.py`: 10 tests, 7 passed and 3 skipped because optional external shader validators are unavailable. Canonical shim syntax-only checks passed for `src/core/World.cpp`, `src/renderer/Renderer.cpp`, `src/extras/custompipes_gl.cpp`, and `src/vehicles/Vehicle.cpp`; Vehicle.cpp used the documented skeleton force-include, and only pre-existing `offsetof`/integer-pointer warnings appeared. `git diff --check` passed. No full game build, GL-driver link, target runtime, frame-pixel OFF comparison, visual calibration or verified map-contact session is claimed.

### Current full debt register after M7

M0 and all runtime debts remain open. No source/unit/syntax result closes runtime or visual evidence. M2A-DEBT-01 is **CLOSED — SOURCE** and M5B-IMPLEMENTATION-GAP-01 is **CLOSED — SOURCE**. All other rows below remain open:

| Debt | Status and closure condition |
|---|---|
| M0 / MA-001…MA-009 | **OPEN [DEBT]** — MA-001 baseline FPS/timing on fixed target; MA-002 independent toggle/transition/restart matrix; MA-003 matched default-vs-baseline captures; MA-004 all-off/fallback references; MA-005 complete PILOT-12 capture set; MA-006 capture manifests; MA-007 target-build runtime tests/logs; MA-008 per-pass timings and evidence-based deferred/G-buffer-vs-RT decision; MA-009 clean-tree target-machine image/FPS acceptance and sign-off. Close only in the agreed runnable Windows GL3 session. |
| M1B-DEBT-01 | **OPEN [RUNTIME-DEBT]** — source portion closed by M1c; runtime confirmation of cascades, snapping, bias and cadence remains. |
| M2A-DEBT-01 | **CLOSED — SOURCE** — mapping scaffold and DF-001 `max_active` single-source requirement accepted; this does not establish runtime map-point identity. |
| M2B-DEBT-01 | **OPEN [RUNTIME-DEBT]** — verify LT-ID ↔ map-point associations; live bindings remain `verified=false`. |
| M3A-DEBT-01 | **OPEN [RUNTIME-DEBT]** — confirm off-frame identity and SSR correctness in runtime. |
| M3B-DEBT-01 | **OPEN [RUNTIME-DEBT]** — calibrate flake scale against per-model UVs and visually verify all eight paint types; direct GGX clearcoat lobe is implemented. |
| M2C-DEBT-01 | **OPEN [RUNTIME-DEBT]** — bind emissive matches to real VC TXDs/textures and visually calibrate intensities. |
| M3C-DEBT-01 | **OPEN [RUNTIME-DEBT]** — calibrate wetness growth/drying and verify drainage masks. |
| M4C-DEBT-01 | **OPEN [RUNTIME-DEBT]** — visually calibrate cloud texture/coverage/speed/color. |
| M4D-DEBT-01 | **OPEN [RUNTIME-DEBT]** — preserve the existing M4d runtime closure criteria; source checks do not close them. |
| M5A-DEBT-01 | **OPEN [PIPELINE/RUNTIME-DEBT]** — with HDR and tonemap enabled, prove >4.0 FP16 values reach ACES and visibly desaturate/roll off. |
| M5C-DEBT-01 | **OPEN [RUNTIME-DEBT]** — confirm RGBA16F target/history, motion-blur compatibility, presentation/fallback and UI ordering. |
| M5D-DEBT-01 | **OPEN [RUNTIME-DEBT]** — visually calibrate LUT curve strength and neon-protection threshold. |
| M5E-DEBT-01 | **OPEN [RUNTIME-DEBT]** — визуальная калибровка сил эффектов — runtime-сеанс. |
| M6-DEBT-01 | **OPEN [RUNTIME-DEBT]** — verify SF-ID mapping to actual map materials and visually calibrate SurfaceLib. |
| M7-DEBT-01 | **OPEN [RUNTIME-DEBT]** — визуальная калибровка скоростей/цветов + будущие C/D/F layers with atlases; verified SF-05/SF-07 contact bindings are needed for mud growth. |
| M7A-DEBT-01 | **OPEN [FUTURE TASK — NOT RUNTIME]** — C/D/F layers and UV masks wait for the future atlas system; current dirt is uniformly modulated. |
| M5B-IMPLEMENTATION-GAP-01 | **CLOSED — SOURCE** — literal bloom pyramid/separable-pass source gap closed by M5B-002; runtime acceptance remains separate. |

M7A-DEBT-01 is explicitly a deferred-scope boundary, not a claim that M7 contains those layers. M8 is the final documentation-only synthesis; it does not add graphical functionality or close any runtime debt.

## 9.2 — M8 final project synthesis

**Source commit:** `VC2V-M8-001` (toggle catalog, runtime-session plan, and eight README recipes). **Report commit:** `VC2V-M8-REPORT-001` (this commit; accepted-hashes and report are updated together). This is documentation only: no graphical feature was added, no runtime session was executed, and no runtime/visual debt was closed.

### Acceptance summary

- Code-synced toggle catalog: [`docs/vc2v-toggle-catalog.md`](../docs/vc2v-toggle-catalog.md). It records actual CLI/INI names/defaults, the independent LT-mapping data model, the 48-light cap, and explicit bloom/HDR, emissive/tonemap, night-wave/catalog, dirt/SurfaceLib, and cloud/sky interactions.
- Reproducible Windows session runbook: [`docs/vc2v-runtime-session-plan.md`](../docs/vc2v-runtime-session-plan.md). It uses the repository VS2022 workflow and covers build/launch, PILOT-12, default-vs-baseline, all-off and isolated toggle variants, combinations, evidence debt closure, and a separately scoped SSIM/golden follow-up.
- README now contains eight representative recipes, including neon night and wet city.
- The accepted-hash registry has a milestone roll-up with one row per M0–M7 plus the canonical sub-milestone hashes, source-acceptance status, remaining debt, reset history, and cumulative snapshot notes. The user-confirmed M7 source/report pair is retained verbatim.
- Full M0-DEBT MA-001…MA-009 closure requirements and all milestone debt conditions remain in the retained debt register above. This M8 synthesis changes no debt status: M2A-DEBT-01 and M5B-IMPLEMENTATION-GAP-01 remain CLOSED — SOURCE; every other listed debt remains open.

### Runtime evidence boundary

No Windows build/launch, PILOT-12 capture, MA-006 manifest review, screenshot comparison, FPS/timing measurement, or live visual calibration was performed for M8. Therefore MA-001…MA-009 and all milestone runtime debts remain as previously recorded. `M7A-DEBT-01` is explicitly **“не runtime: будущая задача (атласная система)”**; it is deferred scope, not a present runtime closure item. Any verified binding, visual closure, and status update must be based on a later real session, with evidence attached. Only then may a distinct `VC2V-M8-DEBT-CLOSURES` follow-up be considered. SSIM/golden-image work and calibration closures remain a separate future M9-canon task.
