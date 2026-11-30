# Roadmap

Agreed with the owner on November 28, 2026. The goal is Lunatic; Normal is
where the method is validated first, then Hard, then Lunatic.

| Step | Status | Decides |
| --- | --- | --- |
| 1. Pipeline at Normal against one opponent (E001) | done: 0/60 → 60/60 | the pipeline works end to end |
| 2. One policy for all ten Arcade opponents (E002) | done: greedy 86/90, 9 of 10 opponents at or above 90% (C002); Arcade 18/20 (A002) | a single generalist learns at Normal |
| 3. Generalist vs specialists at the same per-opponent budget (C001) | done: equal on Patchouli and Alice; the Reimu specialist stalled at 0% | scheme: shared pretraining on all opponents plus per-opponent fine-tunes where needed |
| 4. Validate the chosen scheme at Normal | done: E002 + Remilia fine-tune E006 (100% greedy); Normal Arcade 20/20 (A003) | gate: at least 90% greedy wins against each of the ten opponents on evaluation seeds |
| 5. Hard | done: E007 (from E002, 40M) 90/90; at least 98.3% per opponent (C004); Hard Arcade 19/20 (A004) | C003: E002 already wins 77-100% per opponent at Hard; Hard and Lunatic were identical in every VS COM metric |
| 6. Lunatic | done: E007 + Suika fine-tune E008 clears Lunatic Arcade 50/50 (A006); E007 alone 49/50 (A005) | |
| 7. Lunatic Story (asked for on November 29, 2026) | done: per-stage bundle clears 101/240 complete runs without a continue (S018, 42.1%); clears verified on retail under Wine (S006-S008) | which training changes Story needed: mid-stage starts, damage dealt weighting, episodes with no stock |

## Why Lunatic is different

`Fighter::SelectHitResponse` makes the Hard and Lunatic CPU guard every
guardable hit whenever its current frame allows guarding, always with the
correct high/low guard; Normal skips about one guard in ten. Damage at
Lunatic therefore has to come from punishing the CPU's attack and recovery
frames, unguardable attacks, guard crushes after its spirit reaches zero,
and air-guard restrictions. Candidate adjustments once the Normal scheme is
fixed: a larger spirit-drain reward, and a Normal → Hard → Lunatic
curriculum (Hard already has Lunatic's guard logic).

## Also planned

- Arcade-mode evaluation through the natural random opponent order.
- Retail replay check on Windows (Wine checks pass, including a full Lunatic
  Arcade clear; see docs/HOST.md).
- Story: raise the 1CC rate further (stage 7 ends 136 of S018's 139
  failures, most at the rocks card and the last card); a stage-6 showcase
  member that keeps stock (owner's style request; S017 has knife-heavy
  stages 1-5).
