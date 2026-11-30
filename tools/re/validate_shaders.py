"""Компилирует и линкует все извлечённые шейдеры эталонным компилятором Khronos glslang (GLSL ES 3.00).
python3 validate_shaders.py [SHADERS_DIR] ; GLSLANG=путь к glslang (по умолчанию из PATH)."""
import os, sys, subprocess, glob, csv, tempfile
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
D = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(ROOT, 'src/extras/shaders')
G = os.environ.get('GLSLANG', 'glslang')

def run(*files):
    r = subprocess.run([G, *files], capture_output=True, text=True)
    return r.returncode, (r.stdout + r.stderr).strip()

def stage(p): return 'vert' if p.endswith('.vert') else 'frag'

stats, errs = {}, []
def check(group, files, link=False):
    ok = 0
    for f in files:
        args = (['-l'] if link else []) + list(f if isinstance(f, tuple) else (f,))
        rc, out = run(*args)
        if rc == 0: ok += 1
        else: errs.append((group, args, out[:400]))
    stats[group] = (ok, len(files))

# 1. каждая стадия по отдельности
for grp, pat in (('uber VS', 'uber/vs/*.vert'), ('uber FS', 'uber/fs/*.frag'),
                 ('postfx', 'postfx/*.*'),
                 ('noesis VS', 'noesis/programs/vs/*.vert'), ('noesis FS', 'noesis/programs/fs/*.frag'),
                 ('noesis preprocessed', 'noesis/preprocessed/*/*.*'),
                 ('combos', 'combos/*.[vf][er][ra][tg]')):
    check(grp, sorted(glob.glob(os.path.join(D, pat))))
cv = sorted(glob.glob(os.path.join(D, 'combos/*.vert')))
check('combos link', [(v, v[:-5] + '.frag') for v in cv], link=True)

# 2. линковка программ (VS+FS) убершейдера — все строки programs.tsv
rows = list(csv.DictReader(open(os.path.join(D, 'uber/programs.tsv')), delimiter='\t'))
check('uber link', [(os.path.join(D, 'uber/vs', r['vs'] + '.vert'), os.path.join(D, 'uber/fs', r['fs'] + '.frag')) for r in rows], link=True)
# 3. PostFX: общий VS + 4 FS
pv = os.path.join(D, 'postfx/postfx.vert')
check('postfx link', [(pv, f) for f in sorted(glob.glob(os.path.join(D, 'postfx/*.frag')))], link=True)

# 4. The reVC-specific Im2D adapter must link to the archived contrast pass.
rv = os.path.join(D, 'postfx_revc.vert')
rf = os.path.join(D, 'postfx/postfx_contrast.frag')
check('reVC postfx adapter', [(rv, rf)], link=True)

# 5. Check the runtime concatenation used by librw after the header gained the
# colorcycle matrix helper. This keeps its prefix/header/body assembly honest.
shader_root = os.path.join(ROOT, 'src/extras/shaders')
librw_shaders = os.path.join(ROOT, 'vendor/librw/src/gl/shaders')
preamble = '''#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define FRAGCOLOR(c) (fragColor = c)
precision highp float;
precision highp int;
precision highp sampler2D;
'''
runtime_pairs = []
with tempfile.TemporaryDirectory(prefix='revc-glsl-') as temp:
    for name, vertex, fragment in (
        ('world', 'default_UV2.vert', 'neoWorldVC.frag'),
        ('vehicle', 'neoVehicle.vert', 'neoVehicle.frag'),
        ('gloss', 'neoGloss.vert', 'neoGloss.frag'),
    ):
        defines = '#define DIRECTIONALS\n#define POINTLIGHTS\n#define SPOTLIGHTS\n'
        vert_source = preamble + defines + open(os.path.join(librw_shaders, 'header.vert'), encoding='utf-8').read()
        vert_source += open(os.path.join(shader_root, vertex), encoding='utf-8').read()
        frag_source = preamble + open(os.path.join(librw_shaders, 'header.frag'), encoding='utf-8').read()
        frag_source += open(os.path.join(shader_root, fragment), encoding='utf-8').read()
        vert_path = os.path.join(temp, name + '.vert')
        frag_path = os.path.join(temp, name + '.frag')
        open(vert_path, 'w', encoding='utf-8').write(vert_source)
        open(frag_path, 'w', encoding='utf-8').write(frag_source)
        runtime_pairs.append((vert_path, frag_path))
    check('reVC runtime shaders', runtime_pairs, link=True)

# 6. Noesis: каждый эффект со своим VS (обычный и sRGB)
import re
idx = {}
for line in open(os.path.join(D, 'noesis/INDEX.md'), encoding='utf-8'):
    m = re.match(r'\| (\d+) \| (\w+) \| `.*` \| vs(\d+) \|', line)
    if m: idx[int(m.group(1))] = (m.group(2), int(m.group(3)))
pairs = []
for i, (n, v) in sorted(idx.items()):
    for tag in ('', '_srgb'):
        pairs.append((os.path.join(D, f'noesis/programs/vs/vs{v:02d}{tag}.vert'), os.path.join(D, f'noesis/programs/fs/{i:02d}_{n}.frag')))
check('noesis link', pairs, link=True)

for k, (ok, n) in stats.items(): print(f'{k:22s} {ok}/{n} OK')
for g, a, o in errs[:30]: print('FAIL', g, ' '.join(os.path.relpath(x, D) for x in a if x != '-l'), '\n   ', o.replace('\n', '\n    '))
print('TOTAL FAIL', len(errs))
