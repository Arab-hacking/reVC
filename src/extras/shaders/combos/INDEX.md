| имя | флаги | где | строк VS | строк FS |
|---|---|---|---|---|
| im2d | 0x00000010 | 155bf64/155c1d8 im2d, 17257e4 ImGui | 65 | 40 |
| im2d_cliprect | 0x00200010 | 16cb7ec UI clip-rect | 69 | 57 |
| im3d | 0x00000020 | 155646c/1556a64/15572d8/155c46c im3d | 66 | 44 |
| sky | 0x00100400 | 16f50a0 Sky_Render (+fog из 155d628) | 78 | 81 |
| default | 0x00011400 | 1561bc4 default pipeline + fog/shadow/dirlight | 97 | 80 |
| ped_skin | 0x08000004 | 15725a8 skin pipeline: база 0x08000004, рантайм только 0x2/0x8/0x800/0x2000/0x10000 (без тумана и теней) | 79 | 48 |
| cb_plain | 0x00001400 | 171a148/171a71c -> 171befc | 89 | 75 |
| cb_alphatest | 0x00001402 | 171a390 -> 171befc | 89 | 88 |
| building_daynight | 0x00041400 | 1718108/17197f0/171d850 -> 171befc | 93 | 75 |
| building_daynight_at | 0x00041402 | 1717d74/1718f40/171d68c -> 171befc | 93 | 88 |
| building_lightmap | 0x00441400 | 1718f40/17197f0 -> 171befc | 101 | 91 |
| building_lightmap_at | 0x00441402 | 1718f40 -> 171befc | 101 | 104 |
| building_smoothalpha | 0x00841402 | 171d68c -> 171befc | 93 | 92 |
| building_emissive | 0x01041400 | 1717d74/1718108 -> 171befc | 93 | 97 |
| pbr_emissive | 0x01001400 | 171a148/171a390 -> 171befc | 89 | 97 |
| building_snow | 0x10041400 | 171b51c: + снежный покров | 103 | 89 |
| landscape | 0x20041400 | 171e01c LandMesh terrain | 97 | 98 |
| landscape_at | 0x20041402 | 171de08 LandMesh+alphatest | 97 | 111 |
| landscape_snow | 0x30041400 | 171dc24: LandMesh + снег | 107 | 112 |
| vehicle | 0x08091400 | 171fb7c/171fd98 vehicle (0x10000 уже в базе) | 97 | 92 |
| vehicle_env | 0x08091440 | 171fb7c/171fd98 vehicle + envmap | 105 | 135 |
| water_low | 0x00000200 | 170d6a0/170d870 качество <= 1 (без 155d628 — тумана нет) | 70 | 48 |
| water_mid | 0x00004200 | 170d6a0/170d870 качество 2 | 84 | 88 |
| water_high | 0x0000c200 | 170d6a0/170d870 качество >= 3 | 84 | 98 |
| outline | 0x02000000 | 171b51c проход обводки | 74 | 35 |
| paraboloid_env_building | 0x00040500 | 16d9a34 ParaboloidEnvMap pass (state 17) | 78 | 48 |
| shadowmap_building | 0x00040800 | 16e8ca8 проход карты теней (state 19) | 70 | 33 |
| shadowmap_vehicle | 0x08090800 | 16e8ca8 проход карты теней, машины | 74 | 43 |
| water_reflection_building | 0x00043000 | 170b8ac отражение воды: clip plane (21) + тени (20/22), туман выкл. | 95 | 76 |
