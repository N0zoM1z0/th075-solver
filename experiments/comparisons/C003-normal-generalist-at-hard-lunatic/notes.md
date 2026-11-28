# C003 notes

E002, trained only at Normal, keeps most of its strength at Hard and
Lunatic (greedy, 60 episodes per opponent): 100% against Alice, Patchouli,
Yuyuko and Yukari; 95.0% Marisa, 93.3% Reimu, 86.7% Youmu, 85.0% Sakuya,
81.7% Remilia, 76.7% Suika.

Hard and Lunatic gave identical results for every opponent on every summary
metric (outcomes, rounds lost, damage dealt and taken, mean frames) on the
same seeds. The difficulty-dependent code in the reconstruction is almost
all in Story-mode boss scripts and card AI (aiCardTimer, boss object
patterns); VS COM and Arcade use ChooseAction, and guarding is identical at
2 and 3 (`choice = 16`). In VS COM and Arcade, Hard therefore behaves like
Lunatic on everything these 600 episodes touched. This is evidence, not a
proof for every state; the Hard stage is re-checked at Lunatic (C005).
