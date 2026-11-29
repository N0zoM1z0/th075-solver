# E030-showcase-stages1to4-knives-only

## Purpose

Second try at the owner's style request after E029 (knife damage 4x a
body hit, style barely moved): stages 1-4 where body damage is not
rewarded at all (`reward.damage_dealt` 0; it still wins rounds) and damage
dealt by P1's objects (knives, projectiles; protocol 4) is worth 6 per
10,000 HP. Damage taken, lost rounds (3x) and stock (0/0/1) as in
E024/E029; warm start from E024.

## Result

Completed, 15M decisions; evaluation from the stage starts (two stock)
60/60 wins sampled and greedy (rounds lost, sampled: Reimu 0.06, Marisa
1.44; greedy 0.0, 0.88).

The style moved (`by_stage.txt`, thirds of the run): objects' share of the
damage 7% -> 15% (stage 1), 19% -> 33% (2), 31% -> 43% (3), 10% -> 16% (4),
against 0%, 15%, 15%, 2% for the 1CC members in complete runs (D009). It
costs wins with little stock: in the last third, wins (stock 0/0/1) 100%,
87%, 79%, 63% and P1 rounds lost 0.05, 0.89, 1.40, 1.49 for stages 1-4
(E029, same setup but body damage rewarded: 100%, 98%, 94%, 79%; 0.02,
0.44, 0.93, 1.22).

## Next

S010: E030 for stages 1-4 with the 1CC members for 5-7 in complete runs,
with damage traces (knife share per stage in real runs) and replays.
