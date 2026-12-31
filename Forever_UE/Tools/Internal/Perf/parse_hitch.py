# 解析 game.log 里 stat dumphitches 的统计树：按采样段汇总游戏线程/渲染线程各统计项在慢帧里的耗时。
import sys, re, io, collections
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
path = sys.argv[1]
top = int(sys.argv[2]) if len(sys.argv) > 2 else 30
only = sys.argv[3] if len(sys.argv) > 3 else None
scen = None
thread = None
hitches = collections.OrderedDict()   # scen -> list of (ms, {thread: [(depth, ms, count, name)]})
cur = None
for line in open(path, encoding='utf-8', errors='replace'):
    m = re.search(r'Trace started \(writing to file ".*trace_(.+)\.utrace"', line)
    if m: scen = m.group(1); continue
    if 'LogForeverPerf: Display:' in line: scen = None; continue
    if 'LogStats:' not in line: continue
    body = line.split('LogStats:', 1)[1].rstrip('\r\n')
    m = re.match(r'\s*-+Thread Hitch \d+, Frame \d+\s+([\d.]+)ms', body)
    if m:
        cur = (float(m.group(1)), {})
        if scen: hitches.setdefault(scen, []).append(cur)
        thread = None; continue
    m = re.match(r'\s*-+ (Game Thread|Render Thread|OTHER Thread)', body)
    if m: thread = m.group(1); continue
    if body.strip().startswith('Events history') or body.strip().startswith('-----'):
        if body.strip().startswith('Events history'): thread = None
        continue
    if cur is None or thread is None: continue
    m = re.match(r'^( +)([\d.]+)ms \(\s*(\d+)\)\s+-\s+(.*)$', body)
    if not m: continue
    depth = (len(m.group(1)) - 3) // 2
    name = m.group(4)
    name = re.sub(r' - STAT\S* - STATGROUP\S* - STATCAT\S*$', '', name)
    name = re.sub(r' - STATGROUP\S* - STATCAT\S*$', '', name)
    name = re.sub(r'/Game/Levels/World\.World\.PersistentLevel\.', ' @', name)
    cur[1].setdefault(thread, []).append((depth, float(m.group(2)), int(m.group(3)), name))
for s, hs in hitches.items():
    if only and only != s: continue
    hs2 = [h for h in hs if h[0] < 300]   # 丢掉截图那一帧
    if not hs2: continue
    print('\n==== %s: %d slow frames dumped (excl. screenshot), frame ms avg %.1f max %.1f' % (s, len(hs2), sum(h[0] for h in hs2) / len(hs2), max(h[0] for h in hs2)))
    for th in ('Game Thread', 'Render Thread'):
        agg = collections.defaultdict(lambda: [0.0, 0, 0])
        for ms, d in hs2:
            seen = set()
            for depth, t, c, name in d.get(th, []):
                if name in ('OtherChildren',): continue
                key = name
                if key in seen and name != 'Self': continue
                seen.add(key)
                a = agg[key]; a[0] += t; a[1] += c; a[2] += 1
        print('  -- %s: avg ms per slow frame (frames present / calls per frame)' % th)
        for k, a in sorted(agg.items(), key=lambda x: -x[1][0])[:top]:
            print('   %8.2f  (%3d fr, %6.1f calls)  %s' % (a[0] / len(hs2), a[2], a[1] / max(1, a[2]), k[:110]))
