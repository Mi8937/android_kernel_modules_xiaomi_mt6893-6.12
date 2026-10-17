#!/usr/bin/env python3
"""删掉"符号解析不了"的模块，并连带删掉依赖它们的模块。

背景（2026-10-17 实测，证据在 ramoops 里）：
  Android first-stage init 在**非 recovery** 模式下用 strict 方式喂 modules.load
  （libmodprobe LoadListedModules(true)），任何一个模块 finit_module 失败都会
  LOG(FATAL) -> InitFatalReboot("recovery")。日志里 mtk_bp_thl 报
  "Unknown symbol ccci_set_power_throttle_cb" 之后 13ms 就开始 device_shutdown()，
  接着 reboot: Restarting system with command 'reboot_target=recovery' —— 死循环。

判定方法：把每个 .ko 的 UND 符号和"可解析集合"对比。
  可解析集合 = vmlinux 的导出(out/Module.symvers) + 所有 .ko 的 __kstrtab_* 名字。
  （不能用 Module.symvers 里的模块项，这份树里它只有 vmlinux 的部分。）

用法: prune_unloadable.py <模块目录> <Module.symvers> [--apply]
"""
import os
import subprocess
import sys


def sh(args):
    return subprocess.run(args, capture_output=True, text=True).stdout


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    moddir, symvers = sys.argv[1], sys.argv[2]
    apply_ = '--apply' in sys.argv

    exp = set()
    for line in open(symvers):
        p = line.split()
        if len(p) >= 4:
            exp.add(p[1])

    ko = sorted(f for f in os.listdir(moddir) if f.endswith('.ko'))
    mod_exp, und_map = {}, {}
    for f in ko:
        out = sh(['readelf', '-sW', os.path.join(moddir, f)])
        exported, und = set(), set()
        for line in out.splitlines():
            parts = line.split()
            if len(parts) < 8 or not parts[0].endswith(':'):
                continue
            typ, ndx, name = parts[3], parts[6], parts[7]
            name = name.split('@')[0]
            if name.startswith('__kstrtabns_'):
                exported.add(name[len('__kstrtabns_'):])
            elif name.startswith('__kstrtab_'):
                exported.add(name[len('__kstrtab_'):])
            if ndx == 'UND' and typ in ('FUNC', 'OBJECT', 'NOTYPE'):
                und.add(name)
        mod_exp[f] = exported
        und_map[f] = und

    all_exp = set(exp)
    for s in mod_exp.values():
        all_exp |= s

    broken = {}
    for f in ko:
        missing = sorted(s for s in und_map[f] - all_exp if not s.startswith('__crc_'))
        if missing:
            broken[f[:-3]] = missing
    if not broken:
        print('prune: 所有模块符号都能解析')
        return 0

    deps = {}
    deppath = os.path.join(moddir, 'modules.dep')
    if os.path.exists(deppath):
        for line in open(deppath):
            if ':' not in line:
                continue
            mod, rest = line.split(':', 1)
            mod = mod.strip()
            if mod.endswith('.ko'):
                mod = mod[:-3]
            deps[mod] = [x.strip()[:-3] if x.strip().endswith('.ko') else x.strip()
                         for x in rest.split() if x.strip()]

    dead = set(broken)
    changed = True
    while changed:
        changed = False
        for m, ds in deps.items():
            if m not in dead and any(d in dead for d in ds):
                dead.add(m)
                changed = True

    print('prune: 自身缺符号 %d 个' % len(broken))
    for m, s in sorted(broken.items()):
        print('    %-40s %s' % (m, ', '.join(s[:6])))
    extra = sorted(dead - set(broken))
    if extra:
        print('prune: 连带不可加载 %d 个: %s' % (len(extra), ' '.join(extra)))

    loadpath = os.path.join(moddir, 'modules.load')
    load = [l.strip() for l in open(loadpath) if l.strip()]
    keep = [m for m in load if m not in dead]
    dropped = [m for m in load if m in dead]
    print('prune: modules.load %d -> %d（删 %d）' % (len(load), len(keep), len(dropped)))
    for m in dropped:
        print('    drop %s' % m)

    if apply_:
        open(loadpath, 'w').write('\n'.join(keep) + '\n')
    return 0


if __name__ == '__main__':
    sys.exit(main())
