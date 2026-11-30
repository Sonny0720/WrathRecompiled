"""Combine retained initial checks and explicit retests without hiding failures."""
from pathlib import Path
import array, csv, json, math

ROOT = Path(__file__).resolve().parents[1]
D = ROOT / 'diagnostics'

def rows(path):
    return json.loads(path.read_text())

def evidence(row, folder):
    return dict(row, evidence_directory=str(folder),
                evidence_log=str(folder / row['log']))

def main():
    combined = {}
    with (ROOT / 'CHARACTER_TEST_RESULTS.csv').open(newline='', encoding='utf-8-sig') as stream:
        for row in csv.DictReader(stream):
            combined[(row['player1'], row['player2'])] = row
    sources = [D / 'matrix-alternate-skins/results.json']
    sources += sorted(D.glob('matrix-variants-*/results.json'))
    for path in sources:
        for row in rows(path):
            combined[(row['player1'], row['player2'])] = dict(
                player1=row['player1'], player2=row['player2'],
                initial_status=row['status'], latest_status=row['status'],
                initial_log=str(path.parent / row['log']), latest_log=str(path.parent / row['log']),
                capture=str(path.parent / row['capture']), initial_messages='; '.join(row['errors']))
    retests = sorted(D.glob('matrix-final-retests/*/results.json'))
    retests += sorted(D.glob('matrix-disc-fixed/*/results.json'))
    retests += [D / 'matrix-cyclops-gpu-fixed/results.json']
    for path in retests:
        if not path.exists(): continue
        for row in rows(path):
            key = row['player1'], row['player2']
            combined[key].update(latest_status=row['status'], latest_log=str(path.parent / row['log']),
                                 capture=str(path.parent / row['capture']))
    fields = ['player1','player2','initial_status','latest_status','initial_log','latest_log','capture','initial_messages']
    with (ROOT / 'EXPANDED_CHARACTER_RESULTS.csv').open('w', newline='', encoding='utf-8') as stream:
        writer = csv.DictWriter(stream, fieldnames=fields)
        writer.writeheader(); writer.writerows(combined.values())
    arenas = []
    for parent in ['arena-sweep', 'arena-bonus']:
        for path in sorted((D / parent).glob('*/results.json')):
            for row in rows(path):
                samples = array.array('h', (path.parent / (Path(row['log']).stem + '.pcm')).read_bytes())
                n = len(samples)
                arenas.append(dict(evidence(row, path.parent), audio_seconds=round(n / 96000, 3),
                    audio_rms=round(math.sqrt(sum(v*v for v in samples)/n), 1),
                    audio_peak=max(abs(v) for v in samples),
                    clipped_fraction=sum(v in (-32768,32767) for v in samples)/n))
    (ROOT / 'ARENA_CHECK_RESULTS.json').write_text(json.dumps(arenas, indent=2))
    print(json.dumps(dict(character_pairs=len(combined),
        latest_statuses={s:sum(r['latest_status']==s for r in combined.values()) for s in ['visible_smoke','error','needs_review']},
        arenas=len(arenas), arena_visible=sum(r['status']=='visible_smoke' for r in arenas),
        arena_audio_nonzero=sum(r['audio_rms']>0 for r in arenas),
        arena_audio_hard_clipping=sum(r['clipped_fraction']>0 for r in arenas)), indent=2))

if __name__ == '__main__': main()
