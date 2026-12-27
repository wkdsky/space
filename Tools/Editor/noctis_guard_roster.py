"""Keep the original spawn order (also the expedition save order) and posts."""
import json
import math
from pathlib import Path

# Front to rear in enemies.json order. Retain the gate pair, side aisles and elevated posts.
FORMATIONS = {
    'A': ('LL', 'LLM', 'LMLM', 'LLMMLH', 'LMHMLHMM', 'MMHMHHMMLHLL'),
    'B': ('LL', 'LML', 'MLLM', 'LMLMM', 'LMHMLM', 'LMHMLHHMM'),
    'C': ('LL', 'LLM', 'LLMM', 'MLMML', 'LMHMLMM', 'MLHMHLMMLH'),
    'D': ('LL', 'LM', 'LMLM', 'LLMMM', 'LMMHL', 'LMHMLHMM'),
    'L_CTRL': ('LLMMLM', 'MHLMLMMM'),
    'R_CTRL': ('LLLMLM', 'LHLMMM'),
}

DATA = Path(__file__).resolve().parents[2] / 'Docs/Mars/Noctis/迷宫地图/data'


def data(name):
    return json.loads((DATA / (name + '.json')).read_text(encoding='utf8'))


def spawns():
    guards = data('enemies')['spawns']
    for lane, groups in FORMATIONS.items():
        homes = ([lane + str(i) for i in range(1, 6)] + [lane] if len(lane) == 1
                 else [lane, lane.replace('CTRL', 'BACK')])
        last = 0
        for stage, (home, lineup) in enumerate(zip(homes, groups, strict=True)):
            squad = [g for g in guards if g['home'] == home]
            for guard, code in zip(squad, lineup, strict=True):
                tier = 'LMH'.index(code)
                guard['body'] = ('small', 'medium', 'heavy')[tier]
                rank = stage if len(lane) == 1 else (3 + stage)
                guard['hp'] = math.ceil((14, 42, 104)[tier] * (1 + .017 * rank))
            strength = sum(g['hp'] for g in squad)
            assert strength > last, home
            last = strength
    return guards


def platforms():
    terrain = data('terrain')
    surfaces = {s['id']: s for s in terrain['surfaces']}
    links = {key: set() for key in surfaces}
    for edge in terrain['sockets']:
        a, b = edge['from'], edge['to']
        if a in surfaces and b in surfaces:
            links[a].add(b)
            links[b].add(a)
    for key in surfaces:
        if '_G' in key:
            links[key].add(key[0])
            links[key[0]].add(key)
    return surfaces, links


def watch_posts():
    # Preserve the original save indices, including the eight high sentries.
    surfaces, _ = platforms()
    existing = spawns()
    for g in existing:
        home = g['home']
        if len(home) == 1:
            for number in '12':
                key = home + '_G' + number
                if math.dist(g['xyz'], surfaces[key]['center']) < 1:
                    home = key
                    break
        g['sector'] = home
    used = {g['sector'] for g in existing}
    assert len(used) == 36
    added = []
    for key, site in surfaces.items():
        if key in used or key == 'H':
            continue
        center = site['center']
        district, stage, along = 6, len(added), 0
        if site['kind'] == 'turn':
            district = 'ABCD'.index(key[0])
            path = data('routes')['main'][district]['walkSurface']
            slot = min(range(len(path)), key=lambda i: math.dist(path[i], center))
            assert math.dist(path[slot], center) < .01
            along = 100 * sum(math.dist(a, b) for a, b in zip(path, path[1:slot+1]))
            stage = 6 + int(key.split('_J')[1])
        distance = min(math.dist(center, surfaces[d]['center']) for d in 'ABCD')
        tier = 2 if distance < 30 else 1 if distance < 74 else 0
        if key.endswith(('_FORK', '_RIDGE', '_PC')) or site['kind'] == 'patrol':
            tier = 1
        if key in ('LIFT', 'CROSS', 'KEY'):
            tier = 0
        added.append(dict(sector=key, district=district, stage=stage, along=along,
                          model=tier, hp=math.ceil((14, 42, 104)[tier] * (1 + .017 * tier))))
    assert len(used) + len(added) + 1 == len(surfaces)
    return existing, added
