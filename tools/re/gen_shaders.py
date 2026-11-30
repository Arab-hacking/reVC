"""Генерирует GLSL убершейдера BR эмуляцией gl3_BuildUberVS(0x156e358)/FS(0x156f304) из libblackrussia-client.so"""
import emu_shader as S, os, sys
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
OUT = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(ROOT, 'src/extras/shaders/generated')
NOTEX=0x4000000
RT={'fog':0x400,'shadow':0x1000,'dirlight':0x10000}
COMBOS=[ # имя, флаги (статические из кода), где ставится
 ('im2d',0x10,'155bf64/155c1d8 im2d, 17257e4 ImGui'),
 ('im3d',0x20,'155646c/1556a64/15572d8/155c46c im3d'),
 ('sky',0x100000|0x400,'16f50a0 Sky_Render (+fog из 155d628)'),
 ('default',0x0|0x400|0x1000|0x10000,'1561bc4 default pipeline + runtime'),
 ('building_skin',0x40002,'1717d74/17190c4/171d7d4: colorInterp+alphatest'),
 ('building_daynight',0x40000|0x400|0x1000,'1718108/17197f0/171d850: prelit day/night'),
 ('building_emissive',0x1040000|0x400|0x1000,'1717d74/1718108: day/night+PBR emission'),
 ('building_lightmap',0x440000|0x400|0x1000,'1718f40/17197f0: day/night+tex1 lightmap'),
 ('building_lightmap_skin',0x400004|0x400,'1718f40'),
 ('pbr_emissive',0x1000000|0x400|0x1000,'171a148/171a390'),
 ('alphatest',0x2|0x400|0x1000,'171a390'),
 ('smooth_alpha',0x800004|0x400,'171d68c'),
 ('landscape',0x20040000|0x400|0x1000,'171e01c LandMesh terrain'),
 ('landscape_at',0x20040002|0x400|0x1000,'171de08 LandMesh+alphatest'),
 ('vehicle',0x8090000|0x400|0x1000,'171fb7c/171fd98 vehicle'),
 ('vehicle_env',0x8090040|0x400|0x1000,'171fb7c/171fd98 vehicle + envmap'),
 ('water_low',0x200|0x400,'170d6a0 quality<=1'),
 ('water_mid',0x4200|0x400,'170d6a0 quality==2'),
 ('water_high',0xC200|0x400,'170d6a0 quality>=3'),
 ('plate_snow',0x10000000|0x400|0x1000,'171b51c'),
 ('outline',0x2000000,'171b51c'),
 ('clip_rect',0x200000|0x10,'16cb7ec'),
 ('paraboloid_env',0x100|0x400,'16d9a34 ParaboloidEnvMap pass (state 17)'),
 ('depth_only',0x800,'16e8ca8 (state 19)'),
 ('water_reflection',0x2000|0x10000|0x1000|0x400,'170b8ac (states 20,21,22)'),
]
if __name__=='__main__':
    os.makedirs(os.path.join(OUT, 'bits'), exist_ok=True)
    os.makedirs(os.path.join(OUT, 'combos'), exist_ok=True)
    em=S.mk(); idx=[]
    base=S.build(em,0)
    for b in range(30):
        vs,fs=S.build(em,1<<b)
        open(f'{OUT}/bits/bit{b:02d}_0x{1<<b:08x}.glsl','w').write(f'// flags = 1<<{b}\n// ===== VERTEX =====\n{vs}\n// ===== FRAGMENT =====\n{fs}')
    for name,f,where in COMBOS:
        for gl in (True,):
            vs,fs=S.build(em,f,gl)
            open(f'{OUT}/combos/{name}_0x{f:08x}.vert','w').write(vs.replace('ELF\x02\x01\x01',''))
            open(f'{OUT}/combos/{name}_0x{f:08x}.frag','w').write(fs.replace('ELF\x02\x01\x01',''))
            idx.append(f'| {name} | 0x{f:08x} | {where} | {len(vs.splitlines())} | {len(fs.splitlines())} |')
    open(f'{OUT}/INDEX.md','w').write('| имя | флаги | где | строк VS | строк FS |\n|---|---|---|---|---|\n'+'\n'.join(idx)+'\n')
    print('\n'.join(idx))
