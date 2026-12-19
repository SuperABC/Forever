# 从 game.log 里解析 ProfileGPU 的表格：每段采样、每个队列，列出包含耗时>=阈值的节点(按树缩进)。
import sys, re, io
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
path = sys.argv[1]
thr = float(sys.argv[2]) if len(sys.argv) > 2 else 0.15
maxdepth = int(sys.argv[3]) if len(sys.argv) > 3 else 99
prefix = None
queue = None
rows = []
def flush():
    global rows
    if rows and queue and prefix:
        total = rows[0][2] if rows else 0
        print('\n==== %s / %s  (total %.2f ms)' % (prefix, queue, total))
        for depth, excl, incl, draws, prims, name in rows:
            if incl >= thr and depth <= maxdepth:
                print('%7.2f %7.2f  d%-5s p%-9s %s%s' % (incl, excl, draws, prims, '  ' * depth, name))
    rows = []
for line in open(path, encoding='utf-8', errors='replace'):
    m = re.search(r'ProfileGPU for (\S+)', line)
    if m:
        flush(); prefix = m.group(1); queue = None; continue
    m = re.search(r'GPU Profile for Frame \d+ - (.+?) - GPU', line)
    if m:
        flush(); queue = m.group(1); continue
    if '┃' not in line or ' ms ' not in line: continue
    parts = line.split('┃')
    if len(parts) < 4: continue
    ex = [c.strip() for c in parts[1].split('│')]
    inc = [c.strip() for c in parts[2].split('│')]
    try:
        excl = float(ex[-1].replace('ms', '')); incl = float(inc[-1].replace('ms', ''))
    except ValueError:
        continue
    raw = parts[3].rstrip('\r\n')
    name = raw.strip()
    depth = (len(raw) - len(raw.lstrip(' ')) - 1) // 3
    rows.append((depth, excl, incl, inc[0], inc[2] if len(inc) > 2 else '', name))
flush()
