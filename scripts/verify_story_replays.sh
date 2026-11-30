#!/bin/bash
# Verify a Story evaluation's replays: native playback of all of them
# (th075rl.storyplay, one process), then the retail game under Wine for the
# first N that reproduce natively (th075rl.retail, ~22 min each, one at a
# time: they share the Wine display), then <run dir>/retail-verification.json.
#
#   scripts/verify_story_replays.sh experiments/story/S037-... [N=5]
#
# Commit the retail-verified replays with `git add -f` when the run's replay
# directory is git-ignored (240-run evaluations).
set -eu
cd "$(dirname "$0")/.."
D=${1:?usage: $0 <story run dir> [N]}
N=${2:-5}
.venv/bin/python -m th075rl.storyplay "$D" --processes 1
PICK=$(python3 -I -c "
import json, sys
d = json.load(open(sys.argv[1] + '/native-playback.json'))
L = [v for v in d.values() if isinstance(v, list)][0]
print(' '.join([x['replay'][:-4] for x in L if x['identical']][:int(sys.argv[2])]))" "$D" "$N")
echo "[retail] picked: $PICK"
for r in $PICK; do
    echo "[retail $(date +%H:%M:%S)] $r"
    st=0
    .venv/bin/python -m th075rl.retail "$D/replays/$r.rep" --matches 7 --timeout 4000 > "$D/retail-${r#story-}.log" 2>&1 || st=$?
    echo "[retail $(date +%H:%M:%S)] $r exit $st"
done
python3 scripts/retail_verification.py "$D"
echo "[verify] finished"
