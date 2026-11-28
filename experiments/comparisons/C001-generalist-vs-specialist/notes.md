# C001 notes

At the same per-opponent budget (about 5.33M decisions) the specialists for
Patchouli and Alice match the generalist (100% both, similar damage taken).
The Reimu specialist never left the passive phase: after 8M decisions every
evaluation episode is a timeout (0% wins), while the generalist beats Reimu
in all 60 episodes. One seed per specialist, so this does not show that a
Reimu specialist cannot learn, only that training from scratch on one
opponent can stall where the varied ten-opponent stream did not.

Decision (scheme for Hard and Lunatic): shared pretraining on all opponents,
then per-opponent fine-tuning only where the shared policy falls short,
deployed as a bundle keyed by opponent id.
