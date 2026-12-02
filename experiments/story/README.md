# Story evaluations

Complete Story runs from stage 1 on an unmodified save (`python -m
th075rl.arcade --story`); a run fails at the first continue prompt (1CC).

Where it stands (November 30, 2026): **S042, 232 of 240 runs** (96.7%).
Milestones: S006 7/60 (the first deterministic bundle), S008 14/60, S015
69/240, S019 129/240 (Suika's drop card learned through a curriculum), S029
196/240 (a member for every Suika card), S037 222/240 and S042 232/240
(members for the costliest cards of stages 4-6). The methods are summarized
in [docs/STORY.md](../../docs/STORY.md#training); the open work in
[docs/TODO.md](../../docs/TODO.md). The sections below are in the order the
runs were made.

| Id | Policies | Runs | Cleared | Mean stages cleared | Failures by stage |
| --- | --- | ---: | ---: | ---: | --- |
| S001 | E009 for every stage | 30 | 0 | 3.9 | stage 3: 2, stage 5: 27, stage 6: 1 |
| S002 | E009 for stages 1-4, E012 for 5-7 | 49 | 0 | 3.9 | stage 3: 3, stage 5: 46 |
| S003 | E015 for 1-4, E019 for 5, E016 for 6, E020 for 7 | 50 | 0 | 5.5 | stage 5: 1, stage 6: 25, stage 7: 24 |
| S004 | as S003, stock logged | 30 | 0 | 5.2 | stage 3: 1, stage 6: 19, stage 7: 10 |
| S005 | E015 for 1-2, E024 for 3-4, E023 for 5, E016 greedy for 6, E021 for 7 with E020 for its last card | 30 | **1** | 5.9 | stage 6: 3, stage 7: 26 |
| S006 | as S005 with E025 (greedy) for 6; new runner | 60 | **7** | 6.1 | stage 6: 1, stage 7: 52 |
| S007 | as S006 with E026 for 7 (E020 for its last card) | 60 | **11** | 6.2 | stage 6: 1, stage 7: 48 |
| S008 | as S007 with E020 greedy for the last card | 60 | **14** | 6.2 | stage 6: 1, stage 7: 45 |
| S009 | as S008 with E029 for 1-4 | 60 | 7 | 6.0 | stage 6: 2, stage 7: 51 |
| S010 | showcase: E030 (knife damage only) for 1-4, then as S008; damage traced | 60 | 9 | 5.8 | stage 3: 1, stage 4: 1, stage 6: 6, stage 7: 43 |
| S011 | as S008 with E031 greedy for 6 | 60 | 13 | 6.2 | stage 6: 2, stage 7: 45 |
| S012 | as S008 with E031 (sampled) for 6 | 60 | **16** | 6.2 | stage 6: 1, stage 7: 43 |
| S013 | S008's bundle, 240 runs (contains S008) | 240 | 48 | 6.2 | stage 6: 4, stage 7: 188 (2 softlocks) |
| S014 | S011's bundle (E031 greedy for 6), 240 runs | 240 | 56 | 6.2 | stage 6: 4, stage 7: 180 (6 softlocks in all) |
| S015 | S012's bundle (E031 sampled for 6), 240 runs | 240 | **69** | 6.3 | stage 6: 3, stage 7: 168 |
| S016 | showcase: E030 for 1-4, E032 for 5, E034 greedy for 6, then S008's stage 7; traced | 60 | 3 | 5.5 | stages 3-5: 1 each, stage 6: 21, stage 7: 33 |
| S017 | showcase as S016 with E031 for 6; traced | 60 | 8 | 5.9 | stages 3-5: 1 each, stage 6: 4, stage 7: 45 |
| S018 | S015's bundle with E035 for Suika's round 6, 240 runs | 240 | **101** | 6.4 | stage 6: 3, stage 7: 137 (1 softlock) |
| S019 | S018 with E036 (E035 continued) for round 6, 240 runs | 240 | **129** | 6.5 | stage 6: 3, stage 7: 108 |
| S020 | showcase: E030 for 1-4, E032 for 5, E037 for 6, S018's stage 7; traced | 60 | 19 | 6.1 | stages 3-5: 1 each, stage 6: 7, stage 7: 31 |
| S021 | S019 with E038 for Suika's round 3 (rocks), 240 runs | 240 | 141 | 6.6 | stage 6: 3, stage 7: 96 |
| S022 | S019 with E039 greedy for the last card, 240 runs | 240 | 137 | 6.6 | stage 6: 3, stage 7: 100 |
| S023 | S019 with E038 for round 3 and E039 (sampled) for the last card | 240 | 154 | 6.6 | stage 6: 3, stage 7: 83 |
| S024 | S019 with E038 for round 3 and E039 greedy for the last card | 240 | **156** | 6.6 | stage 6: 3, stage 7: 81 |
| S025 | S024 with E040 for Suika's round 4 | 240 | 157 | 6.6 | stage 6: 3, stage 7: 80 |
| S026 | S024 with E041 for round 2 | 240 | 157 | 6.6 | stage 6: 3, stage 7: 80 |
| S027 | S024 with E042 for round 7 | 240 | 179 | 6.7 | stage 6: 3, stage 7: 58 |
| S028 | S024 with E043 for round 5 | 240 | 149 | 6.6 | stage 6: 3, stage 7: 88 |
| S029 | S024 with E040, E041, E042, E043 (rounds 4, 2, 7, 5) | 240 | **196** | 6.8 | stage 6: 3, stage 7: 41 |
| S030 | S029 without E043 (round 5) | 240 | 191 | 6.8 | stage 6: 3, stage 7: 46 |
| S031 | S029 with E044 (E039 continued) greedy for the last card | 240 | 196 | 6.8 | stage 6: 3, stage 7: 41 |
| S032 | S029 with E045 greedy for the last card | 240 | 199 | 6.8 | stage 6: 3, stage 7: 38 |
| S033 | S029 with E045 (sampled) for the last card | 240 | **200** | 6.8 | stage 6: 3, stage 7: 37 |
| S034 | S033 with E046 for Youmu's round 4 (stage 4) | 240 | 217 | 6.9 | stage 7: 23 (2 softlocks) |
| S035 | S033 with E047 for Yukari's round 2 (stage 6) | 240 | 210 | 6.9 | stage 6: 2, stage 7: 28 |
| S036 | S033 with E048 for Yukari's round 1 (stage 6) | 240 | 202 | 6.8 | stage 6: 1, stage 7: 37 |
| S037 | S033 with E046, E047 and E048 | 240 | **222** | 6.9 | stage 7: 18 (1 softlock) |
| S038 | S037 with E049 for Yuyuko's round 4 (stage 5) | 240 | 230 | 7.0 | stage 7: 10 (1 softlock) |
| S039 | S037 with E050 for Yuyuko's round 2 | 240 | 225 | 6.9 | stage 7: 15 (2 softlocks) |
| S040 | S037 with E051 for Yuyuko's round 1 | 240 | 220 | 6.9 | stage 7: 20 (2 softlocks) |
| S041 | S037 with E052 for Yukari's round 6 (stage 6) | 240 | 217 | 6.9 | stage 7: 23 |
| S042 | S037 with E049, E050, E051 and E052 | 240 | **232** | 7.0 | stage 7: 8 (1 softlock) |

In S002 one run of 50 stalled in StoryRoundRecovery at stage 3. The cause,
found later, is a double knockout (docs/STORY.md); the runner now detects
it and fails the run. The stalled run was killed and is not counted.

S003 is the first bundle whose members win every stage but the last from
the stage start (C008, C009); half the runs reached stage 7. Stage 6 (E016:
98% from its start with two stock, 3.35 rounds lost) failed in 25 of the 49
runs that reached it: a complete run arrives there with less stock. Runs
from S004 on also log the stock at the start and end of each stage.

Stage results from the start-stage menu overstate a complete run: there
every stage starts with two stock, while a real run arrives at stage 5 with
whatever stock stages 1-4 left (S002: stage 5 lost in all 46 runs that
reached it, against 42% for E012 from the stage start in C007).

S004 (same bundle as S003, 30 runs on one process, so a different sample)
logs stock: runs start with 2 and gain 1 in a dialogue before stage 4. The
mean stock spent per cleared stage was 0.0, 0.07, 0.66, 0.55, 0.72 and 1.4
for stages 1-6, so runs reached stage 6 with 1.03 stock and stage 7 with
0.40. Stage 6 ended 19 of 29 runs (18 of them with 0 or 1 stock at its
start); all 10 that reached stage 7 lost there.

## Stage diagnostics (D series)

Runs that start at a later stage from the start-stage menu (`--start-stage
S`): stock two, no continues, not a 1CC. They compare bundle members for the
last stages; `failed_with_boss_rounds_left` shows where runs end.

| Id | Stage 7 policies | Runs | Cleared | Failures by boss rounds left (6..1) |
| --- | --- | ---: | ---: | --- |
| D001 | E017, E020 for the last card | 30 | 2 | 4, 4, 5, 11, 1, 3 |
| D002 | E021 at 1,200 updates, E020 for the last card | 30 | 3 | 0, 2, 8, 6, 3, 8 |
| D003 | E021 | 60 | 11 | 3, 7, 10, 9, 3, 17 (3 softlocks) |
| D004 | E021, E020 for the last card | 60 | 14 | 3, 7, 10, 9, 3, 14 (3 softlocks) |
| D005 | E021, episode_progress fed as in training | 30 | 6 | 1, 1, 4, 5, 5, 8 |
| D006 | E026, damage trace (`--trace-damage`, `worker-*.log.gz`) | 8 | 1 | 1, 0, 0, 3, 0, 3 |
| D007 | E026, E020 for the last card | 60 | **23** | 3, 3, 2, 14, 6, 9 |
| D008 | E026, E028 for round 6, E020 for the last card | 60 | 17 | 2, 0, 7, 16, 7, 11 |
| D009 | S007's bundle from stage 1, damage trace by source | 3 | 1 | (complete runs) |
| D010 | E026, E020 greedy for the last card (2 processes) | 60 | 19 | 5, 1, 2, 19, 7, 7 |
| D011 | E026, E020 for the last card (2 processes, D010's seeds) | 60 | 16 | 5, 1, 2, 19, 7, 10 |
| D012 | E026 greedy, E020 greedy for the last card | 60 | 1 | 59, 0, 0, 0, 0, 0 |
| D013 | E026, E020 greedy for the last card (D007's seeds) | 60 | 23 | 3, 3, 2, 14, 6, 9 |
| D014 | as D013, damage trace (round-6 baseline) | 60 | 23 | 3, 3, 2, 14, 6, 9 |
| D015 | as D014 with E033 (drop curriculum) for round 6 | 60 | 19 | 3, 1, 6, 14, 7, 10 |
| D016 | as D014 with E033 greedy for round 6 | 60 | 27 | 31, 0, 2, 0, 0, 0 |
| D017 | as D014 with E035 (round 6 from E033) for round 6 | 60 | **28** | 2, 0, 3, 11, 4, 12 |
| D018 | as D014 with E035 greedy for round 6 | 60 | 25 | 22, 1, 1, 2, 4, 5 |
| D019 | as D014 with E036 for round 6 | 60 | 28 | 0, 0, 0, 10, 9, 13 |
| D020 | D019 with E038 for round 3 | 60 | 32 | 0, 0, 0, 3, 7, 18 |
| D021 | D019 with E039 greedy for the last card (instead of E020) | 60 | 29 | 0, 0, 0, 10, 9, 12 |
| D022 | D019 with E039 (sampled) for the last card | 60 | 33 | 0, 0, 0, 10, 9, 8 |
| D023 | S024's stage-7 members, traced | 60 | 34 | 0, 0, 0, 3, 7, 16 |
| D024 | D023 with E040-E043 for rounds 4, 2, 7, 5 | 60 | **53** | 0, 0, 0, 0, 3, 4 |
| D025 | stage 4 only, E024, traced | 60 | (stage 4: 60/60) | per-card HP costs, see below |
| D026 | stage 5 only, E023, traced | 60 | (stage 5) | per-card HP costs, see below |
| D027 | stage 6 only, E031, traced | 60 | (stage 6) | per-card HP costs, see below |

Clears were first counted as failures: a run from the start-stage menu ends
at a prompt (phase 12, like the continue prompt) after its last stage, and
the runner took that prompt for a lost run. The counts above come from each
run's stage result (`cleared_corrected` in the files); the runner now ends
such runs as cleared. Up to D004 the runner also left `episode_progress` at
0, which training never shows a policy past a stage's first frame; D005 on
is fed as in training (frames since the member took over, normalized by its
own training cap). E021 wins Suika's stage from its start about a fifth of
the time with six P1 rounds; double-knockout softlocks ended 5% of runs.
A 1CC run reaches stage 7 with two rounds plus whatever stock is left (0.4
on average in S004).

D006 traces every hit in eight E026 runs from the stage-7 start
(`--trace-damage`; `trace-summary.txt` sums them by boss rounds left).
Per run that reached each card, P1 lost (thousands of HP, rounds left 8..1)
2.5, 5.5, **22.9**, 4.5, 7.0, 11.0, 3.7 and 17.0, against 60 for six P1
rounds. Round 6 is the card where Suika rises off screen (action 740) and
drops onto P1's x position (action 741, landing 23 frames after she
reappears 604 pixels up): 164,000 of its 184,000 damage came from her
landing; seven of nine drops in one run hit, P1 being in an attack each
time. Round 3 (rocks, objects 923-927) and the last card (objects 907,
918, 919) come next.

D007 is S007's stage-7 members from the stage start (two stock): 23 of 60
cleared, against 14 of 60 for E021 with E020 (D004). D008 adds E028 as the
round-6 member and does worse (17 of 60): E028 did not learn the card.
D009 traces three complete runs of S007's bundle with protocol-4 damage
attribution (`trace-summary.txt`): P1's objects (knives, projectiles) dealt
0%, 15%, 15%, 2%, 13%, 3% and 50% of the damage on stages 1-7; the rest is
P1's body.

D010 and D011 share their seeds (a run's seed depends on its process, so
D007's 15-process sample is a different one): they play the same until
the last card, where E020 greedy loses 7 of the 26 runs that reach it and
sampled 10. D007 and D011 (same bundle, other seeds) differ by 23 against
16 clears: 60 runs of stage 7 tell apart only large differences.

S005 is the first complete Lunatic Story clear without a continue (run 11
of 30, one process, seed 5,000,011): stock 2, 2, 2, 3, 3, 3, 2 at the
starts of stages 1-7 (one gained in dialogue before stage 4), one stock
spent on stage 6 and one on stage 7, which ended with P1 at 509 HP. With the
members trained under no stock (E023, E024), stages 1-5 spent 0-0.2 stock
per clear (S004: up to 0.72), 27 of 30 runs reached stage 7, with 1.26
stock on average (S004: 0.40); stage 7 ended 26 runs, 9 of them in its
sixth round.

S006 runs with the deterministic runner (game heap in its own arena, hook
on its own stack, dialogue advanced as in playback) and saves the replay of
every clear: 7 of 60 runs cleared (11.7%). Stock spent per cleared stage
was 0.0, 0.13, 0.07, 0.40, 0.18, 0.75 and 1.86 for stages 1-7; 59 runs
reached stage 7, with 1.49 stock on average. The native playback of the
seven replays (`native-playback.json`, `python -m th075rl.storyplay`)
reproduces five runs exactly, every stage's final health and Fighting
frames; the other two desynchronize at stage 4 through Youmu's AI
consuming a recorded random sample (docs/STORY.md). S005's clear could not
be replayed: it was played before these runner changes, and with the
earlier shared heap a run depended on how the host was built.

All five replays that reproduce natively also reproduce on the retail game
under Wine: every stage won with P1's health and rounds at each stage's end
identical to the host (`retail-verification.json`).

S007 changes only the stage-7 member (E026, trained with the stock a
complete run brings): 11 of 60 runs cleared (18.3%). Stages 1-6 play
exactly as in S006 (same members and seeds), so the stock at stage 7 is
the same (1.49 on average); stage 7 spent 1.73 stock per clear (S006:
1.86). Stage 7 cleared 0 of 8 runs that arrived with no stock, 1 of 17 with
one, 8 of 30 with two and 2 of 3 with three. The 48 failures there by boss
rounds left (6..1): 8, 2, 7, 13, 3, 15. Native playback reproduces 7 of
the 11 replays; the other four desynchronize at stage 4 (Youmu's AI, as in
S006).

S008 plays Suika's last card greedily (E020); everything else is S007, with
the same seeds: 14 of 60 runs cleared (23.3%), the three more all at the
last card (failures there 12 against 15). Greedy E026 for the rest of
stage 7 loses at round 6 almost always (D012: 1 of 60 cleared, 59 failures
at 6 rounds left). The native playback reproduces 9 of the 14 replays
(five desynchronize at stage 4).

S009 swaps stages 1-4 to E029 (trained with knife damage weighted 4x; it
lost fewer rounds than E024 from the stage starts): stock spent on stages
1-4 per clear 0.0, 0.02, 0.12, 0.35 (S008: 0.0, 0.13, 0.07, 0.40), runs
reach stage 7 with 1.48 stock (S008: 1.49), and 7 of 60 clear. A change in
an early stage reshuffles every later stage, so S009 is not paired with
S008 past stage 4; with the same stock at stage 7 the gap in clears is
chance (60 runs at ~20%: about +-3). Stock reaching stage 7 is the measure
for changes to stages 1-6.

S010 is the first showcase bundle for the owner's style request: E030
(rewarded for knife damage only) plays stages 1-4, the 1CC members the
rest. 9 of 60 runs cleared, with replays. P1's objects dealt 16%, 31%, 44%,
15%, 14%, 2% and 38% of the damage on stages 1-7 (`trace-summary.txt`;
S007's bundle: 0%, 15%, 15%, 2%, 13%, 3%, 50%). The knives cost stock:
0.39 and 0.45 per clear on stages 3 and 4 (S008: 0.07, 0.40), so runs reach
stage 7 with 1.27 stock (S008: 1.49). Native playback reproduces 6 of the
9 replays (three desynchronize at stage 4).

S011 and S012 replace stage 6's member with E031 (stage 6 with stock
0/0/1 from E025); stages 1-5 are S008's, so the stock reaching stage 7
compares directly: 1.62 with E031 greedy and 1.54 sampled, against 1.49
(stage 6 spent 0.62 and 0.69 stock per clear, S008 0.75). Clears (13 and
16 of 60, S008 14) are within chance; 240-run samples (S013-S015, which
contain these 60 runs) decide.

S013-S015 are the 240-run samples of S008, S011 and S012 (the first four
runs of each process are the 60-run samples, identical run for run). With
E031 sampled for stage 6, **69 of 240** runs cleared (28.8%), against 48
(20.0%) with S008's bundle: paired by seed, 51 runs clear only with E031
and 30 only with E025 (McNemar z = 2.2). E031 greedy cleared 56. Stages 1-5
are the same in all three (stock spent per clear 0.0, 0.08, 0.05, 0.28,
0.20); stage 6 spent 0.82 (E025 greedy), 0.67 (E031 greedy) and 0.72 (E031
sampled) per clear, and runs reached stage 7 with 1.59, 1.73 and 1.68
stock. Stage 7 cleared, by the stock it started with (all six S runs with
these members pooled): 0 of 78 runs with none, 12 of 268 with one, 123 of
430 with two and 81 of 109 with three. E031 sampled becomes stage 6's
member; its runs failing at stage 7 by boss rounds left (6..1): 32, 15, 25,
29, 24, 43. The replays of these runs were kept locally only (~0.8 MB each,
deleted on December 2, 2026 except S042's); verified ones are committed.

S008's nine replays that reproduce natively all reproduce on the retail
game under Wine (`retail-verification.json`, 9/9 identical).

D014 repeats D013 with the damage trace (same results, so tracing does not
change play): round 6 costs 21.0k HP per run, 6.2 drop hits.
`scripts/trace_runs.py` gives per-run figures. E033 (the drop curriculum,
E033 notes) as the round-6 member: sampled (D015) it plays round 6 like
E026; greedy (D016) it splits the runs in two. In 27 it kills the card in
~1,400 frames with 0.1 drop hits, P1 enters round 5 with 1.85 rounds
(D014: 1.57), and all 27 clear (27 of the 29 runs past round 6); in the
other 33 it stops attacking (239 HP dealt) and takes 17.5 drops. 31 of
those 33 fail in D014 too.

E035 trains on whole round-6 episodes from E033 (E035 notes). Sampled as
the round-6 member (D017) it takes 13.6k HP per run there (D014: 21.0k)
and 3.8 drop hits (6.2); 58 of 60 runs get past the card and 28 clear
(paired with D014: 8 runs clear only with E035, 4 only without). Greedy
(D018) it still loops in some runs, like E033.

S016 and S017 are the full showcase bundle (knife-damage members for
stages 1-6 where there is one; `trace-summary.txt` by stage). With E034 for
stage 6 (S016) the stage spends 1.53 stock per clear and ends 21 runs: 3
of 60 clear. With E031 instead (S017) 8 of 60 clear, with replays. P1's
objects deal 16%, 31%, 44%, 15%, 62%, 2% and 39% of the damage on stages
1-7 in S017 (S016: 51% on stage 6). The knife members spend more stock
(stages 3-5: 0.39, 0.45, 0.44 per clear against 0.05, 0.28, 0.20), so runs
reach stage 7 with 1.15 stock (S015: 1.68).

S018 adds E035 (sampled) as the member for Suika's round 6 to S015's
bundle: **101 of 240** complete runs cleared (42.1%; S015 69). Stages 1-6
are S015's (same seeds), so runs reach stage 7 with the same 1.68 stock;
paired, 44 runs clear only with E035 and 12 only without (McNemar z =
4.1). Stage 7 now spends 1.80 stock per clear (S015 2.13) and clears 0 of
16 runs that arrive without stock, 11 of 76 with one, 62 of 112 with two
and 28 of 33 with three (S015: 0, 5, 40, 24). Its failures by boss rounds
left (6..1): 12, 8, 20, 34, 21, 41 (S015: 32, 15, 25, 29, 24, 43). The
first 60 runs (S012's seeds) clear 22.

S015's native playback (`native-playback.json`) reproduces 46 of its 69
replays; the rest desynchronize at stage 4 (Youmu's AI, docs/STORY.md).

S018's native playback reproduces 61 of its 101 replays (the rest
desynchronize at stage 4); five of them are being checked on retail.

E036 continues E035 for 15M decisions (E036 notes). In D019 round 6 costs
7.1k HP per run (D017 13.6k, D014 21.0k), 2.2 drop hits, and every run gets
past rounds 6-4; the clears stay at 28 (paired with D017: 4 each way), the
HP saved going into the last three cards. Per run that reached each card,
rounds 8..1 now cost 2.3, 6.3, 7.1, 6.1, 7.6, 10.8, 6.5 and 13.0k HP. In
complete runs (S019, 240) it counts: **129 of 240** cleared (53.8%; S018
101, paired 40 against 12, z = 3.7). Stage 7 spends 1.51 stock per clear
(S018 1.80); failures there by boss rounds left (6..1): 4, 6, 9, 28, 23,
38.

S020 is the showcase bundle with E037 for stage 6 (body damage 2x, knife
damage 12x; E037 notes) and S018's stage-7 members: 19 of 60 runs cleared
(S017: 8; paired 14 against 3), with replays. P1's objects deal 16%, 31%,
44%, 15%, 62%, 35% and 40% of the damage on stages 1-7; stage 6 spends 0.88
stock per clear (S017 with E031: 0.62) and runs reach stage 7 with 0.98
stock.

S018's five retail checks are all identical (`retail-verification.json`,
replays p0-r0, p0-r2, p0-r3, p0-r6, p0-r7 committed). S019's native
playback reproduces 81 of its 129 replays.

E038 (round 3, the rocks card) and E039 (the last card with stock at
stake) are per-card members trained like E036 (E038, E039 notes). In the
stage-7 D runs (paired with D019) the rocks card costs 5.7k HP per run
with E038 (10.8k) and the last card 9.0-9.1k with E039 (13.0k). In complete
runs each helps alone (S021 141, S022 137, S019 129) and together **156 of
240** clear (S024, 65.0%; paired with S019 32 against 5, z = 4.3). E039
plays the same greedy or sampled (S023 154, 11 against 9; its entropy is
0.17). Stage 7 spends 1.27 stock per clear (S019 1.51) and clears 2 of 16
runs that arrive without stock, 39 of 76 with one, 83 of 112 with two and
32 of 33 with three. Its failures by boss rounds left (6..1): 4, 6, 9, 14,
20, 28.

S024's native playback reproduces 98 of its 156 replays, and the five
retail checks are identical (`retail-verification.json`).

E040-E043 are per-card members for Suika's rounds 4, 2, 7 and 5, trained
like E038 (their notes). Per run in the D runs (D023 = S024's stage-7
members, D024 = with all four; rounds 8..1): 2.3, 6.3, 7.1, 6.1, 7.6, 5.7,
7.0, 10.1k HP in D023 and 2.3, 3.2, 5.0, 3.6, 1.9, 5.0, 3.9, 10.9k in D024;
D024 clears 53 of 60 (D023 34; 24 against 5). Rounds 6 and 3 got cheaper
too with the same members: a card starts from where the previous one
left the fight. Alone in S024's bundle only E042 (round 7) helps clearly
(S027 179, paired 48 against 25); E040 and E041 are even (157 each) and
E043 hurts (S028 149, 9 against 16). Together they make **196 of 240**
(S029, 81.7%; paired with S024 56 against 16, z = 4.6); without E043
(S030) 191 (paired with S029 6 against 11), so all four stay. Stage 7
spends 0.96 stock per clear and clears 6 of 16 runs that arrive with no
stock, 61 of 76 with one, 96 of 112 with two and all 33 with three; its
failures by boss rounds left (6..1): 3, 3, 1, 2, 8, 24.

E044 (E039 trained 15M more) changes nothing in complete runs: S031 clears
196 of 240 like S029 (9 against 9). Its training starts the last card with
refill, where it already wins; complete runs bring less. S029's native
playback reproduces 122 of its 196 replays.

E045 learns the last card from the states S029's bundle reaches (warm-ups
by the bundle's members, no refill, P1 health drawn per episode; E045
notes). As the last-card member it clears 199 (greedy, S032) and 200
(sampled, S033) of 240, against S029's 196 (6 against 3, 9 against 5):
within chance. The native playback of the showcase S020 reproduces 9 of
its 19 replays (the rest desynchronize at stage 4).

A run from the start-stage menu plays only the stage it starts at: after
the stage the game fights on with P1 idle until a prompt, and the runner
counts the run as failed unless it was stage 7 (D025-D027 cleared their
stage in every run; `story.json` lists each stage's result).
`scripts/trace_runs.py --stage S --costs` now stops counting once the
boss's rounds go up. P1's HP lost per card, per run from the menu with two
stock (boss rounds left, first to last):

| Stage (member) | Cards |
| --- | --- |
| 4 Youmu (E024) | 1.7k, **11.1k**, 1.3k, 2.3k, 2.0k |
| 5 Yuyuko (E023) | 1.9k, 0.9k, 5.0k, 1.2k, 4.8k, 4.6k |
| 6 Yukari (E031) | 0.9k, 3.7k, 1.7k, 0.6k, 2.2k, **9.8k**, **8.1k** |

Per-card members for Youmu's round 4 and Yukari's rounds 2 and 1 (E046-E048,
E038's recipe) are next, judged by complete runs (S034-S037).

E046 (Youmu's round 4), E047 and E048 (Yukari's rounds 2 and 1) are
per-card members for the costliest cards of stages 4-6 (their notes).
Stage 4 then spends 0.07 stock per clear (S033 0.28) and stage 6 0.33
(0.72) with both Yukari members; runs reach stage 7 with 2.23 stock (S033
1.68). Alone they make 217, 210 and 202 clears (S034-S036); together
**222 of 240** (S037, 92.5%; S033 200). These change stages 4 and 6, so
the runs differ from S033's after stage 3 and are not paired by seed (34
runs clear only in S037, 12 only in S033). Stage 7 clears 2 of 4 runs that
arrive without stock, 27 of 37 with one, 94 of 98 with two and 99 of 101
with three; its failures by boss rounds left (6..1): 0, 3, 2, 4, 2, 7.

S037's native playback reproduces 130 of its 222 replays, and five retail
checks are identical (`retail-verification.json`).

E049-E051 (Yuyuko's rounds 4, 2 and 1) and E052 (Yukari's round 6) are
per-card members for the next costliest cards of stages 5-6 (their
notes). Alone in S037's bundle they make 230, 225, 220 and 217 clears
(S038-S041; S037 222): E049 helps, E050 is even, E051 and E052 are even or
slightly worse. Together **232 of 240** clear (S042, 96.7%); stage 5 then
spends 0.03 stock per clear (S037 0.23), stage 6 0.29 (0.33), and runs
reach stage 7 with 2.47 stock (2.23). Stage 7 clears 16 of 21 runs that
arrive with one stock, 83 of 85 with two and 133 of 134 with three; no run
arrives without stock. S042 and S038 (E049 alone) differ by 9 against 7
runs: within chance, so most of the gain over S037 is E049's. The eight
failures, all on stage 7, by boss rounds left (6..1): 0, 1, 0, 4, 2, 1
(one of them a double-knockout softlock).

S042's native playback reproduces 137 of its 232 replays (the other 95
desynchronize at stage 4, Youmu's AI); its retail check is open
(docs/TODO.md, item 1). The members of S042 and of the showcase S020 are
kept in git as `experiments/<run>/policy_final.pt` (without optimizer
state); `scripts/story_command.py <story.json> --from-experiments`
rebuilds an evaluation's command from them, and S042's first 60 runs
reproduce exactly that way.

