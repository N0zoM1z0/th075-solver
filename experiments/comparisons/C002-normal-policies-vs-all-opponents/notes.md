# C002 notes

Greedy win rates over 60 episodes per opponent at Normal:

- E002 (one policy, trained against all ten): 100% against eight opponents,
  95.0% against Suika, 86.7% against Remilia.
- E001 (trained only against Youmu): at least 95% against seven opponents,
  88.3% against Remilia, 75.0% against Suika.

A single-opponent policy already transfers to most of the roster at Normal;
training on all ten mainly fixes Suika. Remilia is the hardest matchup for
both and the only one below the 90% gate for E002.
