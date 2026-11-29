# E017-story-stage7-late

## Purpose

Story stage 7 (Suika) after E016 broke her rock card: starts at the cards
with 3, 2 and 1 rounds left plus the stage starts, damage dealt 4x,
refill, warm start from E016. First run whose warm-ups refill P1 after
every boss round; all starts, including the last card's, were reached in
one or two attempts.

## Result

Stopped after 8.1M decisions (0.31 h) to train the last card's phases
(E018). Every start now ends at the last card (`starts.txt`): from two
rounds left the card before it is cleared 96% of the time, from three
rounds left both cards before it about 1.7 times in 2. The last card
(10,000 HP, Suika fixed at the center at y 183) was never cleared; damage
dealt there rose from 280 to 340-440 per 1,000 frames. A damage trace at
3.8M decisions: P1 spent its four rounds (refill plus one stock) around
4,500 HP left, in the phase below 5,000 HP (action 792), hit mostly by her
bullets (objects 919: 54%, 907: 27%).
