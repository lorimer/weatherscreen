# Decisions

Settled decisions for the weatherscreen topic, newest first. "Settled" means the user
chose it, stated it as a constraint, or it has been applied.

This file starts on 2026-12-05. The design record from before it is in `CLAUDE.md`,
which keeps the narrative of how the firmware, the board change and the case got to
where they are; it has not been back-filled into numbered decisions here.

## D-003 No sensor pocket on the case (2026-12-05)

The vented BME280 pocket at the rear-left of the base is **deleted**. The user's call
after handling the first print: "The box is not needed."

Why: its hollow interior cut straight through the left cheek -- the buttress that
carries the screen's lean -- which left the top of that cheek bridging over the void.
That was the overhang visible on the printed part. With the pocket gone the cheek is
solid from the plate down to the base.

This overrides the original case requirement "the BME280 away from the electronics'
heat" (still listed in CLAUDE.md as something the user asked for). The sensor now has
no mount at all: see Q-001.

## D-002 The USB-C aperture is sized for a plug, not the socket (2026-12-05)

The left-edge window is 9.3 x 18 mm and `--check` pushes a 7.5 x 13 mm envelope through
it, standing for the overmoulded body of a right-angle plug. The receptacle itself is
only 8.94 x 3.2, and sizing the hole to that would have been a second way to get this
opening wrong.

The window stops at `x = -CAV_X` so the front datum rib is untouched, and 0.2 mm above
the retainer's groove so the retainer still has an unbroken channel to run in.

## D-001 One body, one retainer, no fasteners (2026-12-04)

Recorded in full in `CLAUDE.md`, "The case: no fasteners". Kept here as a pointer
because later decisions lean on it.
