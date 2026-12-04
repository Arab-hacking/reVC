# VC2V runtime toggle catalog (M8)

Names and defaults below are taken from the current source/config loaders. `reVC.ini` means the game's main settings file, not a file under `config/`. INI boolean values use the spelling accepted by the loader (normally `on`/`off` or `true`/`false`). The catalog is a control reference, not evidence that any option has been runtime-verified.

| Name | Config / CLI | What it enables | Dependencies / interactions | Default | Milestone |
|---|---|---|---|---|---|
| `sky` | CLI `--v2v-sky=on/off`; profile `--v2v-test-profile=...` | Test-only atmosphere sky path | CLI/profile test switch; may be combined independently with other three test switches | ON in default state; profile `default` | BM-006 |
| `sun_shadows` | CLI `--v2v-sun-shadows=on/off`; profile | Test-only sun-shadow path | Independent test switch; CSM config is a separate renderer feature | ON in default state | BM-006 |
| `water_reflections` | CLI `--v2v-water-reflections=on/off`; profile | Test-only water-reflection path | Independent test switch; separate from water SSR | ON in default state | BM-006 |
| `color_grade` | CLI `--v2v-color-grade=on/off`; profile | Test-only color-grade path | Independent test switch | ON in default state | BM-006 |
| Test profiles | CLI `--v2v-test-profile=all-on\|all-off\|sky-only\|sun-shadows-only\|water-reflections-only\|color-grade-only` | Sets the four BM-006 test switches | Profiles apply as a group; individual CLI flags are also supported | No profile (`default`) | BM-006 |
| Capture plan | CLI `--v2v-capture=<plan-path>` | Executes the V2V capture plan and writes captures/manifest | Requires a valid plan JSON and runnable game; manifest records capture metadata | Not active unless passed | M0 / MA-006 |
| `light_phys.enabled` | `reVC.ini` `[Lighting]` | Physical-light path | Independent of catalog enable; configured reference lux and HDR limit are in the same `[Lighting]` section | OFF (`GL3PhysicalLight::Enabled=false`) | M1a |
| `csm_snap.enabled` | `reVC.ini` `[csm_snap] enabled` | Stabilizes/snaps shadow cascade sampling | CSM snap ranges/bias parameters are read from `[csm]`; snapping is meaningful with cascaded shadows configured | OFF | M1b |
| `csm.enabled` | `reVC.ini` `[csm] enabled` | Enables cascaded shadow path | Requires valid/default `[csm]` cascade parameters; combine with `csm_snap.enabled` for snapped cascades | OFF | M1c |
| `lights_catalog.enabled` | `reVC.ini` `[Lighting]` | Enables LT-01…LT-40 runtime catalog | Catalog data from `config/lights_catalog.ini`, storage limit `max_active=48`; live light mapping requires verified LT bindings | OFF | M2a |
| LT mapping | `config/lt_mapping.ini` `[mapping]` rows, `verified=true` per binding | Associates catalog IDs with runtime emitters | Mapping is data, not an independent boolean toggle; current placeholders are `verified=false` and inert until real correspondence is established | No verified mappings | M2b |
| `emissive_masks.enabled` | `config/emissive_masks.ini` | Adds mapped material emissive-mask contribution | TXD/texture matching must be bound and verified for real assets; contribution enters linear HDR before tonemap | OFF | M2c |
| `carpaint_types.enabled` | `config/carpaint_types.ini` | Enables material-specific car paint/clearcoat types | GL3 vehicle material path; keep independent of emissive/dirt testing | OFF | M3b |
| `ssr.enabled` | `config/ssr.ini` | Screen-space reflections on the water path | Water-only SSR; needs scene history/depth path. Separate from BM-006 `water_reflections` | OFF | M3a |
| `wetness.enabled` | `config/wetness.ini` | Enables wetness state/material response | Uses weather/rain inputs and configured drainage; SurfaceLib can provide materials but is a separate opt-in | OFF | M3c |
| `sky_phys.enabled` | `config/sky_phys.ini` | Physical sky/lighting model | Independent sky system; cloud layers can run with this either ON or OFF | OFF | M4a |
| `night_wave.enabled` | `config/night_wave.ini` | Time/district modulation of night lighting | Multiplies available catalog/emitter contributions; does not create mapped lights | OFF | M4b |
| `cloud_layers.enabled` | `config/cloud_layers.ini` | Layered cloud rendering | Independent loader: works with `sky_phys` ON or OFF | OFF | M4c |
| `fog_phys.enabled` | `config/fog_phys.ini` | Physical fog/scattering path | Uses sky/weather settings where available; no hard requirement that `sky_phys` be ON | OFF | M4d |
| `hdr_target.enabled` | `config/hdr_target.ini` | FP16 HDR scene target | Enables HDR scene path; pair with tonemap for intended presentation | OFF | M5c |
| `bloom.enabled` | `config/bloom.ini` | HDR bloom extraction/pyramid | Requires `hdr_target.enabled=on`; otherwise warning R-059 and no-op on LDR. Emissive contributes before tonemap and can feed bloom | OFF | M5b |
| `tonemap_aces.enabled` | `config/tonemap_aces.ini` | ACES tonemap presentation | Intended with HDR target; tests of >4.0 values require HDR and tonemap enabled | OFF | M5a |
| `lut_grade.enabled` | `config/lut_grade.ini` | LUT-based grade | Post-tonemap grade path; visual strength remains a calibration debt | OFF | M5d |
| `postfx_final.enabled` | `config/postfx_final.ini` | Final post-FX layer | Independent opt-in; tune/verify against complete post stack | OFF | M5e |
| `surface_lib.enabled` | `config/surface_lib.ini` | Surface ID/material property library | Dirt uses its `dirt_color`; verified surface bindings are still needed for map material behavior | OFF | M6 |
| `dirt.enabled` | `config/dirt.ini` | Vehicle dirt layers A/B | DRT-013 requires OFF by default. Mud layer B depends on verified contact-surface bindings; color lookup uses SurfaceLib `dirt_color` | OFF | M7 |

### Safe combinations to remember

- Bloom without HDR is explicitly a warning plus no-op (R-059).
- Emissive mask contribution is added in linear HDR before tonemapping.
- `night_wave` modulates catalog/emitter contribution; it does not replace the catalog or verified mapping.
- Dirt's canonical tint comes from SurfaceLib `dirt_color`; mud additionally awaits verified contact bindings.
- Cloud layers are not gated on `sky_phys`; their loader works with either sky state.
- The four BM-006 test toggles/profiles are command-line test controls, not feature INI files.
