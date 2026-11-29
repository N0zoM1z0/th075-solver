# E022-story-stage6-careful

## Purpose

Yukari's stage (Story stage 6) from the start with lost rounds 3x (as E015
for stages 1-4) and damage dealt 4x, to spend less stock there: in complete
runs (S004) it took 1.4 stock per clear. Warm start from E016.

## Result

Stopped after about 4M decisions: no trend (`starts.txt`, windows of 100
updates). Wins in training stayed between 77% and 88% and P1's lost rounds
(stock included) between 4.0 and 4.6; the policy's KL per update rose to
0.08 near the end. Replaced by E025, which sets the stock at the start per
worker (0/1/1/2) instead.
