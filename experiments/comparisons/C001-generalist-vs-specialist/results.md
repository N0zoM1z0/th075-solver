# C001-generalist-vs-specialist

Per opponent and on the same 60 evaluation seeds: E002 generalist (final, ~5.33M decisions of that opponent) vs a specialist at the same budget and at 8M decisions

| Entry | Opponent | Difficulty | Policy | Checkpoint decisions | Win rate (95% CI) | Rounds lost | HP taken | Frames |
| --- | --- | --- | --- | ---: | --- | ---: | ---: | ---: |
| generalist E002 final | Patchouli | Normal | sampled | 39,997,440 | 1.00 [0.94, 1.00] | 0.00 | 2125 | 2534 |
| generalist E002 final | Patchouli | Normal | greedy | 39,997,440 | 1.00 [0.94, 1.00] | 0.00 | 1896 | 2452 |
| specialist at 5.33M | Patchouli | Normal | sampled | 5,184,000 | 1.00 [0.94, 1.00] | 0.00 | 3933 | 4001 |
| specialist at 5.33M | Patchouli | Normal | greedy | 5,184,000 | 1.00 [0.94, 1.00] | 0.00 | 2694 | 3776 |
| specialist final (8M) | Patchouli | Normal | sampled | 7,994,880 | 1.00 [0.94, 1.00] | 0.00 | 1922 | 3228 |
| specialist final (8M) | Patchouli | Normal | greedy | 7,994,880 | 1.00 [0.94, 1.00] | 0.00 | 1555 | 3014 |
| generalist E002 final | Alice | Normal | sampled | 39,997,440 | 1.00 [0.94, 1.00] | 0.00 | 1443 | 2736 |
| generalist E002 final | Alice | Normal | greedy | 39,997,440 | 1.00 [0.94, 1.00] | 0.00 | 1344 | 2687 |
| specialist at 5.33M | Alice | Normal | sampled | 5,184,000 | 1.00 [0.94, 1.00] | 0.00 | 2004 | 2717 |
| specialist at 5.33M | Alice | Normal | greedy | 5,184,000 | 1.00 [0.94, 1.00] | 0.00 | 2179 | 2758 |
| specialist final (8M) | Alice | Normal | sampled | 7,994,880 | 1.00 [0.94, 1.00] | 0.00 | 2066 | 2719 |
| specialist final (8M) | Alice | Normal | greedy | 7,994,880 | 1.00 [0.94, 1.00] | 0.00 | 2386 | 2790 |
| generalist E002 final | Reimu | Normal | sampled | 39,997,440 | 1.00 [0.94, 1.00] | 0.02 | 4404 | 3442 |
| generalist E002 final | Reimu | Normal | greedy | 39,997,440 | 1.00 [0.94, 1.00] | 0.02 | 3991 | 3247 |
| specialist at 5.33M | Reimu | Normal | sampled | 5,184,000 | 0.00 [0.00, 0.06] | 0.92 | 13957 | 10800 |
| specialist at 5.33M | Reimu | Normal | greedy | 5,184,000 | 0.00 [0.00, 0.06] | 0.88 | 12507 | 10800 |
| specialist final (8M) | Reimu | Normal | sampled | 7,994,880 | 0.00 [0.00, 0.06] | 0.82 | 12754 | 10800 |
| specialist final (8M) | Reimu | Normal | greedy | 7,994,880 | 0.00 [0.00, 0.06] | 0.13 | 8384 | 10800 |
