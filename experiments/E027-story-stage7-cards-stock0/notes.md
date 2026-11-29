# E027-story-stage7-cards-stock0

## Purpose

Suika's cards with little stock, the method that cut stock use on stages
3-5 (E023, E024): every worker starts at one of her cards (rounds left 7-1,
refill: two P1 rounds) with 0 or 1 stock, so an episode ends once P1 has
lost two or four rounds. Reward as in E021/E026 (dealt 10x, taken 0.5x);
warm start from E026.

## Result

Stopped at 1,840 of 3,906 updates (14.1M decisions, 0.5 h): no start
improved (`starts.txt`, windows of 250 updates). With stock 0, boss rounds
cleared per episode stayed flat: from 7 rounds left 1.4-1.7, from 6 left
0.7, from 5 left 2.8-3.1, from 4 left 1.2-1.4, from 3 left 0.6-0.9, from 2
left 1.2, last card 30-49% wins. Some starts with 1 stock went down (4 left:
55% -> 39%, 3 left: 58% -> 46%).

Why (D006, a damage trace of E026 from the stage start): on round 6 (6
rounds left, a 2,500-HP card) Suika rises off screen for about 270 frames
(action 740, no hurt boxes), then reappears 604 pixels above P1's x
position and falls 30 pixels per frame (action 741); she lands 23 frames
later and hits P1 for 2,450-3,000 within about 80 pixels, airborne or not.
Seven of nine drops hit; at the drop P1 was nearly always in an attack
(actions 3xx-5xx, 700). Per cycle P1 dealt about 300 and took about 2,700:
with dealt 10x and taken 0.5x that trade scores +0.30 - 0.14, so the reward
does not ask for the dodge, and the stock-0 episode end alone did not
either. Round 6 took 22,900 HP per run (2.3 P1 rounds of the 6 a stage
start with two stock has).

## Next

E028: a round-6 bundle member (`s7r6`) trained from round-6 starts only,
episodes won when the boss reaches 5 rounds left (`env.story_end_round`),
with damage taken weighted higher.
