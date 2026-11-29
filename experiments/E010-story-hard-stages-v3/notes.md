# E010-story-hard-stages-v3

## Purpose

Story stages 5-7 (Yuyuko, Yukari, Suika) at Lunatic with observation
protocol 3 (24 object slots, bullet-density grid, stock), warm-started from
E009 by lossless expansion; five workers per stage.

## Result

Stopped after 4.6M decisions (0.37 h) to switch to mid-stage starts (E011).
Training episodes, sampled: stage 5 rose from 17% to 31% wins, stage 6 moved
between 37% and 49%, stage 7 stayed at 0% with about 4.7 of Suika's 8
rounds cleared per episode. Every stage-7 episode spent all of P1's rounds
and stock on the later cards, which full-stage episodes reach too rarely to
learn: the motivation for training from mid-stage starts.
