"""Keep the original spawn order (also the expedition save order) and posts."""
import json
import math
from pathlib import Path

# Front to rear in enemies.json order. Retain the gate pair, side aisles and elevated posts.
FORMATIONS = {
    'A': ('LL', 'LLM', 'LLLM', 'LLMMLM', 'LLHMLMMM', 'LMHMLMMMLHLL'),
    'B': ('LL', 'LML', 'LLLM', 'LMLML', 'LLHMLL', 'LMLMLHMML'),
    'C': ('LL', 'LLM', 'LLLM', 'LLMML', 'LLHMLLM', 'MLLMHLMMLL'),
    'D': ('LL', 'LM', 'LLLM', 'LLLMM', 'LLLHL', 'LMHMLLMM'),
    'L_CTRL': ('LLLMLM', 'LHLMLMMM'),
    'R_CTRL': ('LLLMLM', 'LHLMLM'),
}


def spawns():
    src = next((Path(__file__).resolve().parents[2] / 'Docs/migong').glob('*/data/enemies.json'))
    guards = json.loads(src.read_text(encoding='utf8'))['spawns']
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
