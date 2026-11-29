# E013-story-late-rounds-refill

## Purpose

E012's curriculum with `story_refill`: at mid-stage starts P1 gets full
health and two rounds (training only), warm start from E012.

## Result

Stopped after 7.9M decisions (0.52 h) at a plateau (`starts.txt`, windows
of 500 updates). The last cards improved and held: Yuyuko's from 42% to
50-57%, Yukari's from 36% to about 50%. Two cards stayed at zero:

- Yukari with two rounds left: about 0.02 boss rounds cleared per episode
  throughout.
- Suika with three rounds left (action 780: rocks erupting under P1 and
  splitting as they land, repeated every 180-240 frames): boss rounds
  cleared fell from 0.08 to 0.01 while damage taken per 1,000 frames fell
  from 5,700 to 3,600 and damage dealt from 630 to 250.

The policy learned to avoid damage rather than deal it. Under the
symmetric damage reward a hit avoided is worth a hit landed, and with
gamma 0.995 the reward for clearing a round lies thousands of frames
away; clearing a 5,000-HP card with 20,000 HP of P1 rounds needs a
dealt/taken ratio above 0.25. Next: E015 with damage dealt weighted 4x on
these cards.
