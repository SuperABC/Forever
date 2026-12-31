# 汇总若干次运行目录里的 ue_*.json 指标：summ.py <dir> [<dir>...]
import sys, json, glob, os, io
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
keys = ['frame.avg', 'frame.p50', 'frame.p95', 'frame.p99', 'frame.max', 'frame.jitter_avg', 'frame.over_1p5x_median', 'frame.over_2x_median', 'units.frames',
        'game.avg', 'game.p95', 'game.p99', 'game.max', 'render.avg', 'render.p99', 'rhi.avg', 'gpu.avg', 'gpu.p95', 'gpu.p99', 'gpu.max',
        'bound.game', 'bound.render', 'bound.gpu', 'slow.frames', 'hitches', 'draw_calls.avg', 'draw_calls.max', 'primitives.avg',
        'loading.sync_loads', 'loading.flush_max', 'scene.actors', 'scene.citizen_actors', 'scene.vehicle_actors', 'scene.uobjects',
        'memory.used_physical', 'memory.peak_used_physical', 'memory.used_virtual', 'vram.texture_streaming', 'vram.texture_non_streaming']
P = ['perf.idle', 'perf.night', 'commute', 'junction', 'ride.plane', 'ride.train']
cols = []
for d in sys.argv[1:]:
    M = {}
    for f in glob.glob(os.path.join(d, 'ue_*.json')):
        j = json.load(open(f, encoding='utf-8'))
        for m in j['metrics']: M[m['name']] = m['value']
        for c in j['checks']:
            if not c['passed']: print('FAIL', os.path.basename(d), c['name'], c['detail'])
    tag = os.path.basename(d.rstrip('/\\')).split('_', 2)[-1]
    for p in P:
        if (p + '.frame.avg') in M: cols.append((tag[:9] + ':' + p.replace('perf.', '').replace('ride.', ''), p, M))
    extra = {k: v for k, v in M.items() if any(x in k for x in ['skip_seconds', 'boot.seconds', 'peak_', 'crossing', 'camera_', 'lamp'])}
    print(os.path.basename(d), {k: round(v, 1) for k, v in extra.items()})
print('%-26s' % '' + ''.join('%16s' % c[0][-15:] for c in cols))
for k in keys:
    print('%-26s' % k + ''.join('%16.1f' % c[2].get(c[1] + '.' + k, float('nan')) for c in cols))
