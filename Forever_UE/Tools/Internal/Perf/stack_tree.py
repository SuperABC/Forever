# 分析 stacks_<前缀>_folded.txt：每个样本是"根;...;叶 次数"。
# 用法：stack_tree.py <folded> <frame_avg_ms> [root_regex] [min_pct] [max_depth]
# 输出：1) 各模块自身占比 2) 项目自己的函数(Forever/Core/Basic)按包含占比排序 3) 以 root_regex 为根的调用树
import sys, re, io, collections
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
path = sys.argv[1]
frame_ms = float(sys.argv[2])
root_re = re.compile(sys.argv[3]) if len(sys.argv) > 3 and sys.argv[3] != '-' else None
min_pct = float(sys.argv[4]) if len(sys.argv) > 4 else 0.4
max_depth = int(sys.argv[5]) if len(sys.argv) > 5 else 7
samples = []
total = 0
for line in open(path, encoding='utf-8', errors='replace'):
    line = line.rstrip('\n')
    if not line: continue
    stack, _, n = line.rpartition(' ')
    n = int(n)
    samples.append((stack.split(';'), n))
    total += n
def short(name):
    name = name.replace('UnrealEditor-', '')
    name = re.sub(r'std::_Hash<std::_Umap_traits<([^,]+),([^,]+),.*', r'unordered_map<\1,\2>::op', name)
    name = re.sub(r'std::(\w+)<.*?>::', r'std::\1<..>::', name)
    return name[:110]
def is_ours(name):
    return ('!' in name) and not name.endswith('!?') and (name.startswith('UnrealEditor-Forever') or name.startswith('Basic!') or name.split('!')[0] in ('Sample', 'Empty', 'Wxdj', 'Yuanshen', 'Tutorial', 'UnrealEditor-ForeverTest'))
ms = lambda n: n / total * frame_ms
print('samples %d, frame avg %.2f ms  (1%% = %.3f ms/frame)' % (total, frame_ms, frame_ms / 100))
# 1) 自身占比按模块
self_mod = collections.Counter()
wait = 0
ours_any = 0
for st, n in samples:
    leaf = st[-1]
    self_mod[leaf.split('!')[0].replace('UnrealEditor-', '')] += n
    if any(is_ours(f) for f in st): ours_any += n
print('\n-- self time by module (leaf frame)')
for k, v in self_mod.most_common(14): print('  %5.1f%%  %6.2f ms  %s' % (100 * v / total, ms(v), k))
print('  stacks passing through project code: %.1f%% = %.2f ms/frame' % (100 * ours_any / total, ms(ours_any)))
# 2) 项目函数包含占比
incl = collections.Counter(); selfc = collections.Counter()
for st, n in samples:
    seen = set()
    for f in st:
        if is_ours(f) and f not in seen:
            seen.add(f); incl[f] += n
    if is_ours(st[-1]): selfc[st[-1]] += n
print('\n-- project functions by inclusive time (incl%  incl ms  self%)')
for k, v in incl.most_common(45):
    if 100 * v / total < min_pct: break
    print('  %5.1f%%  %6.2f ms  self %5.1f%%  %s' % (100 * v / total, ms(v), 100 * selfc[k] / total, short(k)))
# 3) 最外层项目函数(每个样本里从根数第一个项目函数)：互不重叠，可以相加
outer = collections.Counter()
for st, n in samples:
    for f in st:
        if is_ours(f): outer[f] += n; break
print('\n-- outermost project function per sample (non-overlapping, sums to the "through project code" share)')
for k, v in outer.most_common(30):
    if 100 * v / total < min_pct / 2: break
    print('  %5.1f%%  %6.2f ms  %s' % (100 * v / total, ms(v), short(k)))
# 4) 调用树
if root_re:
    class Node:
        __slots__ = ('n', 'ch')
        def __init__(self): self.n = 0; self.ch = {}
    root = Node()
    for st, n in samples:
        idx = next((i for i, f in enumerate(st) if root_re.search(f)), -1)
        if idx < 0: continue
        node = root; node.n += n
        prev = None
        for f in st[idx:]:
            f = short(f)
            if f.endswith('!?') and f == prev: continue   # 连续的同模块未知帧合并
            prev = f
            node = node.ch.setdefault(f, Node()); node.n += n
    print('\n-- call tree under /%s/: %.1f%% = %.2f ms/frame' % (root_re.pattern, 100 * root.n / total, ms(root.n)))
    def dump(node, depth):
        for k, c in sorted(node.ch.items(), key=lambda x: -x[1].n):
            if 100 * c.n / total < min_pct: continue
            print('  %5.1f%% %6.2f ms %s%s' % (100 * c.n / total, ms(c.n), '  ' * depth, k))
            if depth < max_depth: dump(c, depth + 1)
    dump(root, 0)
