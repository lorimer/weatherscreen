# Open

Questions, unresolved items and stretch goals for the weatherscreen topic. Settled
things move to `docs/decisions.md`; the longer "ideas not done" list lives in
`CLAUDE.md`.

## Q-001 Where does the BME280 go? -- CLOSED 2026-12-05

Settled by `docs/decisions.md` D-004: a vented bay in the left-hand end of the ballast
well. Kept here only as a pointer; delete on the next pass.

## Q-002 The bottom-edge connector opening (raised 2026-12-05)

`EDGE_OPENINGS` still cuts the bottom wall for the connector at x 41.06..49.06, which is
another of the same blocks as the battery socket. Nothing in this build plugs into it.
Kept because it costs nothing and the first print has it. Delete it on the next change
to that wall if it is still unused.

## Q-003 Reprint or cut the printed body? -- CLOSED 2026-12-05

Settled by `docs/decisions.md` D-005: reprint the body, reuse the printed retainer.

## Q-004 The sensor bay is open at the top (raised 2026-12-05)

The bay vents to room air through the back of the base, but its top is open to the
inside of the case, so some of the air it sees has been past the electronics. Closing
the top would need a 27 mm bridge over the bay -- printable, but a lid is exactly the
shape that caused the D-003 overhang, so it was left off.

Worth revisiting only if the logged temperature reads high against a known-good
thermometer in the same room. The sea-level pressure reduction uses temperature, so a
few degrees of bias there is not nothing.
