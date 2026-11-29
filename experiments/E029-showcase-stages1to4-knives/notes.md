# E029-showcase-stages1to4-knives

## Purpose

First try at the owner's style request (more varied play, Sakuya's
knives): stages 1-4 with knife damage weighted 4x a body hit
(`reward.damage_dealt_obj` 3 on top of damage 1, protocol 4), otherwise
E024's setup (stock 0/0/1, lost rounds 3x); warm start from E024. In the
S007 bundle P1's objects deal 0%, 15%, 15% and 2% of the damage on stages
1-4 (D009).

## Result

Completed, 15M decisions in 0.47 h; evaluation from the stage starts
(two stock) 60/60 wins sampled and greedy. The style barely moved
(`by_stage.txt`, thirds of the run): object share of the damage 3.9% ->
6.6% (stage 1), 12% -> 11% (2), 25% -> 26% (3), 6% -> 8% (4). About 40% of
decisions stay 236236D, which in Sakuya's action dispatch is only a forward
dash (selftest: P1 actions 1 4 1 4 200 207); C actions rose from 0.2% to
~2.5% of decisions. A knife bonus of 3 per 10,000 HP is small next to a
lost round (3), so the proven melee stays.

As a side effect the stage-start results improved: wins with stock 0
on stage 2 91% -> 98%, P1 rounds lost per episode 0.71 -> 0.44 (stage 2),
1.07 -> 0.93 (stage 3); stage 4 stayed at ~80% and 1.2. S009 tries E029 as
the 1CC member for stages 1-4.

## Next

E030: body damage not rewarded at all, knife damage 6 per 10,000 HP.
