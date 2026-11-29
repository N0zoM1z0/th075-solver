# Story evaluations

Complete Story runs from stage 1 on an unmodified save (`python -m
th075rl.arcade --story`); a run fails at the first continue prompt (1CC).

| Id | Policies | Runs | Cleared | Mean stages cleared | Failures by stage |
| --- | --- | ---: | ---: | ---: | --- |
| S001 | E009 for every stage | 30 | 0 | 3.9 | stage 3: 2, stage 5: 27, stage 6: 1 |
| S002 | E009 for stages 1-4, E012 for 5-7 | 49 | 0 | 3.9 | stage 3: 3, stage 5: 46 |

In S002 one run of 50 stalled in StoryRoundRecovery at stage 3: the runner
pressed A during knockout screens, which can keep P1's round-ready flag
unset. The runner now presses A only in dialogue and stops a stage after
three times the episode frame cap; the stalled run was killed and is not
counted.

Stage results from the start-stage menu overstate a complete run: there
every stage starts with two stock, while a real run arrives at stage 5 with
whatever stock stages 1-4 left (S002: stage 5 lost in all 46 runs that
reached it, against 42% for E012 from the stage start in C007).
