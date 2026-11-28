# Arcade evaluations

Full Arcade runs (Sakuya, random opponent order, first loss ends the run).

| Id | Difficulty | Policies | Runs | Cleared | Losses by opponent |
| --- | --- | --- | ---: | ---: | --- |
| A001 | Normal | E001 final for every opponent | 20 | 14 (70%) | Marisa 1, Remilia 2, Yuyuko 2, Suika 1 |
| A002 | Normal | E002 final for every opponent | 20 | 18 (90%) | Remilia 2 |
| A003 | Normal | E002 final, E006 (Remilia fine-tune) for Remilia | 20 | 20 (100%) | none |
| A004 | Hard | E007 final for every opponent | 20 | 19 (95%) | Suika 1 |
| A005 | Lunatic | E007 final for every opponent | 50 | 49 (98%) | Suika 1 (10th match) |
| A006 | Lunatic | E007 final, E008 (Suika fine-tune) for Suika | 50 | 50 (100%) | none |

A clear needs ten straight match wins, so a 97% per-match win rate already
caps the clear rate near 74%; high clear rates need about 99% per match.

In A006 P1 kept on average 8,370 of 10,000 HP per match; 123 of the 500 matches
were won without taking damage, and the closest ended with 104 HP left.

Retail check: run p0r0 of A006 (a Lunatic clear) played back on the unmodified
executable under Wine with the same result and P1 health in all ten matches
(`A006-E007-plus-suika-lunatic/retail-check.json`).
