# E018-story-suika-last-card

## Purpose

Suika's last card (stage 7, one round left, 10,000 HP; its patterns change
below 7,500, 5,000 and 2,500 HP) from its start and from starts with her
health set to each phase boundary (training only, `story_starts` third
entry), plus the card before it and the stage start. Damage dealt 4x,
refill, warm start from E017.

## Result

Stopped after 4.4M decisions (0.14 h). No phase moved (`starts.txt`):
damage dealt per 1,000 frames stayed near 400 on the whole card and 280 in
the 7,500 phase, and fell in the two last phases (4,999: 68 -> 32; 2,499:
72 -> 40) while damage taken fell too. A state trace at 300 updates showed
Suika fixed in the air at the center (640, 183) with a hurt box through most
of the phase below 5,000 HP (animation stages 2-3), while the policy kept to
the far side of the screen and hit her once in 5,572 frames. Reaching her
means crossing dense bullets, a trade that stays negative locally at 4x
damage dealt; followed by E020 with dealt 10x and taken 0.5x.
