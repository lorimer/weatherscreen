# Open

Questions, unresolved items and stretch goals for the weatherscreen topic. Settled
things move to `docs/decisions.md`; the longer "ideas not done" list lives in
`CLAUDE.md`.

## Q-001 Where does the BME280 go? (raised 2026-12-05)

D-003 deleted the vented sensor pocket, and nothing replaced it, so the sensor has no
mount and no vent to room air. The original requirement was to keep it away from the
electronics' heat, which rules out simply dropping it in the board cavity.

Needs a decision from the user. Options, cheapest first:

- **Nothing in the case.** Hot-glue the BME280 inside the base's rear corner and let it
  breathe through the back openings. Costs no reprint and no model change; the
  electronics are 60 mm away and above it, which is the right side of them for heat.
- **Vent slots plus two posts** in the base's rear wall, no protruding box, so there is
  nothing for a cheek to bridge over. Needs a model change and a reprint.
- **A smaller box merged into the cheek** so the cheek stays solid through it. Needs a
  model change and a reprint, and puts the box back.

## Q-002 The bottom-edge connector opening (raised 2026-12-05)

`EDGE_OPENINGS` still cuts the bottom wall for the connector at x 41.06..49.06, which is
another of the same blocks as the battery socket. Nothing in this build plugs into it.
Kept because it costs nothing and the first print has it. Delete it on the next change
to that wall if it is still unused.

## Q-003 Is the first printed body being reused or reprinted? (raised 2026-12-05)

The two fixes of 2026-12-05 change the body. The printed one can be rescued with a
rotary tool -- the USB-C window is through a 5 mm wall and the pocket can be cut off --
or the body can be reprinted (about 5 h of the pair's 5-7). Which one decides whether
anything else should be bundled into the same reprint.
