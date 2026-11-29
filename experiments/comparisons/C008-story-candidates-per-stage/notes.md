# C008 notes

Whole Story stages from the stage start, greedy, 60 episodes each.

- E015 wins stages 1-4 every time and loses 0.00, 0.45, 1.17 and 1.22
  rounds there (2.84 in all).
- E016 wins stage 6 98% of the time (E009: 82% in C006) with 3.35 rounds
  lost; stage 7 0%.
- E013, trained on mid-stage starts with refill, regressed on whole stages:
  0% on stages 5-7. For stage 5 the best policy so far is E012 (42% in
  C007).

Bundle so far: E015 for stages 1-4, E012 for 5, E016 for 6; stage 7 has
no policy that wins.
