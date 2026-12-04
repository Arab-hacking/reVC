# VC2V single Windows runtime session plan (M8)

**Purpose:** reproducibly collect target evidence for the still-open M0 and milestone debts. This is a plan, not a record of an executed session. Budget 2–4 hours on the agreed Windows machine with the game assets, driver, and capture storage available. No settings or visual results are assumed.

## Before the session

- Use a clean checkout of the selected M8 head commit; record full commit hash and executable SHA-256.
- Have VS2022/MSBuild, CMake, and the source submodules available. Store artifacts in a dated session folder and preserve original-resolution PNGs and logs.
- Prepare four fixed viewpoints (Ocean Beach, Downtown, pier, Ocean Drive), clear weather, and camera positions that can be repeated. If any viewpoint cannot be reached, record it as unavailable rather than substituting silently.
- Capture plan syntax is `--v2v-capture=plan.json`. Confirm the plan file and output directory before launching.

## Phase 0 — build and launch confirmation (15–30 min)

From a PowerShell prompt at repository root, follow the repository's VS2022 workflow:

```powershell
# Build GLFW 3.3.2 (only if the matching SDK is not already available)
git clone --depth 1 --branch 3.3.2 https://github.com/glfw/glfw.git glfw-src
cmake -S glfw-src -B glfw-build -A x64 `
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 `
  -DGLFW_BUILD_EXAMPLES=OFF -DGLFW_BUILD_TESTS=OFF -DGLFW_BUILD_DOCS=OFF `
  -DUSE_MSVC_RUNTIME_LIBRARY_DLL=ON
cmake --build glfw-build --config Release
New-Item -ItemType Directory -Force glfw-sdk/include, glfw-sdk/lib-vc2022 | Out-Null
Copy-Item glfw-src/include/GLFW glfw-sdk/include/ -Recurse -Force
Copy-Item glfw-build/src/Release/glfw3.lib glfw-sdk/lib-vc2022/ -Force

./premake5.exe vs2022 --with-librw --no-full-paths --glfwdir64=glfw-sdk
if ($LASTEXITCODE -ne 0) { throw "Premake failed: $LASTEXITCODE" }
& msbuild build/reVC.sln /m /p:Configuration=Release `
  /p:Platform=win-amd64-librw_gl3_glfw-oal `
  /fl "/flp:logfile=msbuild.log;verbosity=normal"
if ($LASTEXITCODE -ne 0) { throw "MSBuild failed: $LASTEXITCODE" }
```

Verify `bin/win-amd64-librw_gl3_glfw-oal/Release/reVC.exe` exists, record its SHA-256, launch it, and confirm the game reaches a controllable scene. Save build log and launch outcome. A failed build/launch stops runtime acceptance; retain the failure evidence.

## Phase 1 — PILOT-12 and manifest (25–40 min)

Run §20.8 PILOT-12: 4 locations × 3 in-game times (12:00, 19:00, 01:00), clear weather = 12 captures. Keep one stable camera per location and record actual coordinates/view direction. Use the capture-plan runner, e.g.:

```powershell
& "bin/win-amd64-librw_gl3_glfw-oal/Release/reVC.exe" --v2v-capture=plan.json
```

Write/retain MA-006 manifest rows for every image: case/scene, backend, full source commit, executable hash, resolution, GL vendor/renderer/version, GPU and driver package/version, in-game hour, weather, active profile and each atmosphere flag, image filename, local capture timestamp/timezone, and `verified` state. Do not mark `verified=true` until checked. Confirm exactly 12 PILOT images and matching manifest entries.

## Phase 2 — default HEAD vs baseline (20–30 min)

At matched scene, time, weather, camera, resolution and UI state, capture default HEAD and the available pre-change baseline. Record profile/config state and complete MA-003 manifest. Compare side-by-side and record any difference; do not declare indistinguishability without evidence. If no runnable baseline artifact exists, record MA-003 blocked and why.

## Phase 3 — controlled toggle matrix (45–75 min)

1. Run BM-006 `--v2v-test-profile=all-off` and capture MA-004 all-off plus a separately identified fallback reference under matched conditions.
2. From all-off, turn on each BM-006 switch separately using `--v2v-sky=on`, `--v2v-sun-shadows=on`, `--v2v-water-reflections=on`, `--v2v-color-grade=on`; capture each variant.
3. Exercise every feature switch individually from the matched baseline configuration, restoring baseline between variants; take one screenshot per variant and add a CSV row listing the exact config delta, scene/time, expected visible path, observed result, image, and warnings/log references. Cover `light_phys.enabled`; `csm_snap.enabled`; `csm.enabled`; `lights_catalog.enabled`; LT mapping as diagnostic only (do not mark placeholders verified); `emissive_masks.enabled`; `carpaint_types.enabled`; `ssr.enabled`; `wetness.enabled`; `sky_phys.enabled`; `night_wave.enabled`; `cloud_layers.enabled`; `fog_phys.enabled`; `hdr_target.enabled`; `bloom.enabled` (also record its expected R-059 no-op when HDR remains off); `tonemap_aces.enabled`; `lut_grade.enabled`; `postfx_final.enabled`; `surface_lib.enabled`; and `dirt.enabled`. For features that require valid bindings, log the unavailable binding as the result rather than fabricating visible output. Bloom's HDR-enabled behavior is also covered in the dedicated combination below.
4. Capture these combinations separately: (a) `csm.enabled + csm_snap.enabled`; (b) `hdr_target + tonemap_aces + bloom + emissive_masks`; (c) `wetness + surface_lib + dirt`; (d) `night_wave + lights_catalog`; (e) `sky_phys + cloud_layers + fog_phys`. For each, capture a matched off reference too. Keep `dirt.enabled=off` unless deliberately testing it; its shipped/default state remains OFF.
5. Test repeated toggle changes/relaunches, area/interior transitions, pause/resume and restart for MA-002. Record stale state, fallback, warnings, and crashes, including negative results.

## Phase 4 — close evidence debts one at a time (30–60 min; defer overflow)

Do not batch claims: attach evidence and update status for each row independently.

- **M2B / LT:** identify actual VC source/map-point correspondence, replace placeholders and set verified only for proven bindings; capture visible output.
- **M6 / SurfaceLib:** bind SF IDs to actual map materials as verified, and record observed material behavior.
- **M2C / TXD:** bind emissive matches to actual TXDs/textures and calibrate intensities; retain before/after captures.
- Add actual date and session identifier to the relevant config comments (LT, SurfaceLib, TXD/emissive) only when bindings are evidenced; never claim a comment itself is proof.
- Perform outstanding visual calibrations individually: M1B cascades/snap/bias/cadence; M3A SSR and OFF-frame identity; M3B eight paint types/flake UV scale; M3C wetness growth/drying/drainage; M4C cloud texture/coverage/speed/color; M4D fog; M5A HDR >4.0 rolloff; M5C FP16/history/fallback/UI order; M5D LUT/neon protection; M5E final effect strengths; M6 SurfaceLib; M7 dirt rates/colors and mud binding.
- Record FPS plus CPU/GPU per-pass timings and methodology for MA-001/MA-008; run applicable atmosphere/shadow/shader tests with real target logs for MA-007. Do not infer a deferred/G-buffer-vs-RT decision without measurements.

## Phase 5 — status and evidence reconciliation (10–20 min)

For each debt, mark OPEN, CLOSED, or BLOCKED only with its specified evidence, note artifact paths, and preserve unresolved statuses. Update `tests/report.md`, `DECISIONS.md`, and `docs/vc2v-accepted-hashes.md` without changing canonical earlier hashes. A later, separate `VC2V-M8-DEBT-CLOSURES` task/commit may be created only after the session and evidence review; M8 itself does not close debt.

## Phase 6 — explicitly separate future task

SSIM/golden-image infrastructure under BM-012 and any remaining calibration closures belong to a separate future task under the M9 canon. They are not part of this session and must not be described as completed by M8.
