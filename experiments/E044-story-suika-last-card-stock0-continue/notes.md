# E044-story-suika-last-card-stock0-continue

## Purpose

E039 continued for 15M decisions: Suika's last card with stock 0/0/1 (E020's
starts), damage dealt 10x, taken 1x, lost rounds 2x, ent_coef 0.001,
warm-ups by E026. In S029 the last card ended 24 of the 41 stage-7 failures.

## Result

Completed, 15M decisions (0.57 h). From the card's start with no stock,
wins went from 99% to 100% and P1 rounds lost from 0.53 to 0.39 (E039 ended
at 0.58); damage taken per episode 4,941 -> 4,479.

In complete runs (S031: S029 with E044 greedy for the last card, 240
runs): 196 of 240, the same as S029 (paired 9 against 9).

Training episodes start the card with refill (full health, two rounds),
where the card is already won; in complete runs P1 arrives with what the
earlier cards left. More training from refilled starts does not move that.

## Next

Train the last cards from the states the bundle reaches: warm-ups that play
the bundle's members, without refill.
