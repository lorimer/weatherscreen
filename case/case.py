#!/usr/bin/env python3
"""
Old Man Weather - 3D-printed tabletop case for the
Elecrow CrowPanel ESP32 HMI 7.0" (DIS08070H, 800x480).

Two printed parts and NO fasteners of any kind:

  1. body      - the whole case in one piece: bezel, board cavity, sloped back, side
                 cheeks, base and the ballast well. Prints base down.
  2. retainer  - drops into the open top AFTER the board and holds it. Its four ribs
                 press the PCB back against the body's front datum ribs; its edges run
                 in grooves in the side walls; its top flange closes the slot and
                 becomes the top bezel strip, and also caps the board so it cannot lift
                 out. Gravity holds the retainer itself in. Prints flat, ribs up.

The display is lowered in from the top, down a track: the body's front ribs bear on the
PCB's front face, the retainer's ribs on its back. Vertical insertion is what makes a
screwless design possible at all -- a rib that only ever slides along the board's face
never has to be flexed, snapped or threaded past it.

Every number for the display comes from Elecrow's own STEP assembly
("3D file/3D_File_CrowPanel_7.0-ESP32_HMI-3.0.stp" in
github.com/Elecrow-RD/CrowPanel-7.0-HMI-ESP32-Display-800x480), measured with --check.
The rib positions in particular are measured, not chosen: see RIB_X, CORRIDORS and
RETAINER_RIBS. --check also walks both parts down their insertion paths, because a
design can be clear once seated and still have no way to get there.

Coordinates (body "local"): X to the viewer's right, Y up the screen, Z toward the
viewer; Z = 0 is the front face of the glass, the glass is centred on X = Y = 0.

./out holds exactly two printable parts, body.stl and retainer.stl (with .step beside
them). Geometry that only exists for render_preview.py to draw goes in ./out/views and
should never reach a slicer.

Usage:
    pip install cadquery
    python3 case.py                         # writes STL + STEP into ./out
    python3 case.py --check board.stp       # also checks clearances and both insertions
Change parameters below (tilt, wall...) and re-run.
"""
import argparse
import math
from pathlib import Path

import cadquery as cq

# ----------------------------------------------------------------------------- display
# The module is a bonded glass + metal frame with square corners -- no corner radius,
# unlike the Waveshare's R7.88.
GLASS_W, GLASS_H, GLASS_R, GLASS_T = 164.86, 100.55, 0.0, 6.35
# Rear of the display module behind the glass border, local coords
MODULE = dict(x0=-82.43, x1=82.43, y0=-50.27, y1=50.27)
PCB = dict(x0=-90.5, x1=90.5, y0=-51.71, y1=52.29)
PCB_FRONT_Z = -3.80             # the face the body's front ribs bear on
PCB_BACK_Z = -5.40              # the face the retainer's ribs bear on (1.6 mm of FR4)
DEEPEST_PART_Z = -10.92         # tallest connectors (the left-edge USB-C shell)
# Openings through a wall for a connector, by the edge they face.
#
# The left edge carries TWO look-alike blocks, and this is where the first printed case
# went wrong (found by hand on 2026-12-05, after a 6 hour print): it opened the wall at
# the lower one, which is the battery socket, and left the USB-C port -- 28.3 mm, or
# 1.11 in, higher up -- walled in. Telling them apart from the STEP alone:
#
#   USB-C      y  -4.88..+4.06   z  -8.60.. -4.40   7.3 x 8.9 x 4.2, and the only one
#                                                   with a 4.6 x 6.7 x 0.7 tongue in it
#   battery    y -32.68..-24.68  z -10.92.. -5.39   8.7 x 8.0 x 5.5, hollow, no tongue
#
# The tongue is the test. Both blocks are connector-shaped and the battery socket is the
# bigger of the two, so size is no guide at all.
EDGE_OPENINGS = [dict(what="USB-C power", edge="left",
                      x0=-90.32, x1=-83.02, y0=-4.88, y1=4.06, z0=-8.60, z1=-4.40),
                 # Bottom edge, x 41.06..49.06: another of the same blocks. Nothing in
                 # this build plugs into it; the opening is kept because it costs
                 # nothing and the first print has it.
                 dict(what="unused connector", edge="bottom",
                      x0=41.06, x1=49.06, y0=-51.53, y1=-42.83)]
# What has to fit through the USB-C aperture is not the receptacle (8.94 x 3.2) but the
# overmoulded body of a right-angle plug, which is roughly twice as thick. The aperture
# is sized from this envelope and --check pushes the envelope through it.
PLUG_W, PLUG_T, PLUG_REACH = 13.0, 7.5, 25.0
# HY2.0 headers (I2C for the BME280, UART, GPIO) all sit along the TOP edge, which the
# open top now leaves reachable.
HEADERS = [(-17.86, -5.86), (14.14, 26.14), (46.14, 58.14)]
HEADERS_Y = 51.99
SD_SLOT = dict(x0=-63.61, x1=-52.61, y_bottom=-54.10)  # card inserts from the bottom edge

# ----------------------------------------------------------------------------- case
CLEAR = 0.35        # gap around the glass
WALL = 5.0          # side wall: 4.0 before, raised to leave 2.8 mm outside the grooves
LEDGE = 3.0         # window lip, inside the module's black border
LEDGE_Z = -3.0
INNER_DEPTH = 20.0  # glass front to inside of back wall (deepest part is -10.92)
BACK_T = 3.0
EDGE_CHAMFER = 1.0

# --------------------------------------------------------------- screwless retention
# The old design held the board with four M3 x 6 screws into bosses at x = +/-87. Those
# bosses were the ONLY thing setting the display's front-to-back position, so removing
# the screws means replacing that datum, not just deleting it.
#
# The replacement is a pair of continuous ribs in the same place, plus ribs on the
# retainer pressing from behind. Where they can go is measured, not chosen. The board is
# lowered in from the top, so a rib sweeps the WHOLE HEIGHT of the board's face: it is
# only safe in a corridor that is clear for all of it. The scan behind "measured" is
# per 1 mm column of x: the frontmost structure (bare PCB or display module) against the
# frontmost component in the same column, over the full height of the board.
#
#   PCB front face: the strips outboard of the module, x +/-83.0..90.5, carry nothing in
#   front of the FR4 anywhere up the board -- hence two full-height front ribs.
#
#   PCB back face: the board's rear is bare FR4 at z = -5.40, but almost all of it has
#   something standing off it -- the USB-C shell and the four HY2.0 headers reach back to
#   -10.92, the ESP32 shield to -8.59. The full-height clear corridors are narrow and
#   there are only four of them; CORRIDORS records them and RETAINER_RIBS sits in them.
RIB_X = (83.0, 90.5)               # front datum ribs, mirrored to -x
# Every full-height clear corridor on the back of the board, by 1 mm column:
CORRIDORS = ((-80.0, -68.0), (-33.0, -19.0), (27.0, 40.0), (59.0, 64.0))
# A rib in each, centred, 4 mm wide where the corridor allows it.
RETAINER_RIBS = ((-74.0, 4.0), (-26.0, 4.0), (34.0, 4.0), (61.5, 3.0))
RIB_W = 4.0                        # the front ribs' depth is set by the strip they fill

RETAINER_T = 3.0                   # plate thickness
RETAINER_Z = -12.0                 # plate front face: 1.07 mm behind the deepest part
GROOVE_D = 2.2                     # how far the plate's edges reach into the side walls
SLIDE_CLEAR = 0.3                  # fit of the plate in its grooves, and so the board's
                                   # total front-to-back play once assembled
TOP_LIP_Y = 50.5                   # the flange's lip stops just above the module's edge
TOP_LIP_Z = -2.5                   # and well clear of the PCB front face at -3.8

TILT_DEG = 18.0             # screen leans back this much from vertical
STAND_W = 160.0
STAND_PLATE_T = 4.0
BASE_T = 5.0
BASE_DEPTH = 115.0
CHEEK_T = 5.0
# The base is as wide as the shell. It used to be STAND_W + 2 * CHEEK_T = 170, which was
# fine when the stand printed on its own, but the one-piece body prints base down and
# the shell's full 191.7 mm would start in mid-air 10.9 mm either side of a 170 mm base.

OUT = Path(__file__).resolve().parent / "out"
VIEWS = OUT / "views"          # geometry for the preview renderer, never for a slicer

# The PCB is wider than the display module here (181 vs 164.86), so the shell is sized
# by the board, not the glass.
PCB_W = PCB["x1"] - PCB["x0"]
PCB_H = PCB["y1"] - PCB["y0"]
OUTER_W = max(GLASS_W, PCB_W) + 2 * (CLEAR + WALL)
OUTER_H = max(GLASS_H, PCB_H) + 2 * (CLEAR + WALL)
OUTER_R = 6.0                       # the shell's own corner radius; the module is square
BACK_Z = -(INNER_DEPTH + BACK_T)

CAV_X = PCB_W / 2 + CLEAR           # board cavity half-width
# The board is NOT centred on the glass -- its centre sits 0.29 mm above it -- and it is
# lowered in and left to rest on the cavity floor. So the floor is the y datum and gets
# no clearance under it; all of the slack is above, where the retainer's flange covers.
FLOOR_Y = PCB["y0"]
CAV_Y1 = PCB["y1"] + CLEAR
GROOVE_X = CAV_X + GROOVE_D         # how far the retainer's edges reach out
TOP_OPEN = OUTER_H                  # cuts run this far up: well past the top face


def rrect(w, h, r, z0, z1, x=0.0, y=0.0):
    """Rounded rectangle prism from z0 to z1 (z0 < z1).

    r <= 0 gives a square-cornered prism: the CrowPanel module has no corner radius,
    and OCC refuses a zero or negative fillet rather than ignoring it.
    """
    s = (cq.Workplane("XY").workplane(offset=z0).center(x, y)
         .rect(w, h).extrude(z1 - z0))
    return s.edges("|Z").fillet(r) if r > 0.01 else s


def slab(w, y0, y1, z0, z1, x=0.0, r=0.0):
    """Prism with an explicit y range, for everything referenced to the cavity floor."""
    return rrect(w, y1 - y0, r, z0, z1, x=x, y=(y0 + y1) / 2)


def cyl(d, z0, z1, x, y):
    return cq.Workplane("XY").workplane(offset=z0).center(x, y).circle(d / 2).extrude(z1 - z0)


# ----------------------------------------------------------------------------- the shell
def shell():
    """The bezel and board cavity, open at the top so the display can be lowered in."""
    body = rrect(OUTER_W, OUTER_H, OUTER_R, BACK_Z, 0)
    body = body.faces(">Z").edges().chamfer(EDGE_CHAMFER)

    # Three stacked pockets, front to back. All three now run out through the TOP face:
    # the module, the LCD stack behind it and the PCB each have to travel down past the
    # top wall, so the top wall over the cavity is gone and the retainer replaces it.
    #   1. the window the user sees through,
    #   2. the module pocket, 3 mm deep, which the module's border sits in,
    #   3. the board cavity, wider than both, because the PCB overhangs the module by
    #      8 mm on each side.
    body = body.cut(rrect(GLASS_W - 2 * LEDGE, 2 * TOP_OPEN, max(GLASS_R - LEDGE + 1.5, 0),
                          -INNER_DEPTH, 1, y=TOP_OPEN - (GLASS_H / 2 - LEDGE)))
    body = body.cut(rrect(GLASS_W + 2 * CLEAR, 2 * TOP_OPEN, GLASS_R + CLEAR,
                          LEDGE_Z, 1, y=TOP_OPEN - (GLASS_H / 2 + CLEAR)))
    body = body.cut(slab(2 * CAV_X, FLOOR_Y, TOP_OPEN, -INNER_DEPTH, LEDGE_Z, r=2.0))

    # Grooves for the retainer's edges, in the side walls, also open at the top.
    for sx in (-1, 1):
        body = body.cut(slab(GROOVE_D + 1, FLOOR_Y, TOP_OPEN,
                             RETAINER_Z - RETAINER_T - SLIDE_CLEAR, RETAINER_Z + SLIDE_CLEAR,
                             x=sx * (CAV_X + (GROOVE_D + 1) / 2 - 0.01)))

    # Service openings in the back wall (cables, headers). The board no longer has to
    # pass through here -- it comes in from the top -- so these are sized for fingers
    # and a cable, not for the board.
    #
    # Three of them, not one 150 mm window: the body prints base down, which stands the
    # back wall up at 18 degrees off vertical, and the material above an opening has to
    # bridge its full width. 46 mm bridges; 150 mm sags. The two pillars between them
    # also stiffen the wall the retainer's grooves are cut into.
    for cx in (-50.0, 0.0, 50.0):
        body = body.cut(rrect(46, 78, 6, BACK_Z - 1, -INNER_DEPTH + 0.01, x=cx, y=-2))

    # USB-C faces out of the LEFT edge of this board, so it gets a slot through the side
    # wall rather than the back. See EDGE_OPENINGS for which block is which.
    for u in EDGE_OPENINGS:
        cx, cy = (u["x0"] + u["x1"]) / 2, (u["y0"] + u["y1"]) / 2
        w = (u["x1"] - u["x0"]) + 8
        h = (u["y1"] - u["y0"]) + 8
        if u["edge"] == "left":
            # Only the side wall stands between the connector and the room -- the board
            # cavity is already open from z -3.0 back -- so this is one window through
            # that wall, sized for a plug rather than for the socket.
            #
            # Two things bound it. It stops at x = -CAV_X so the front datum rib, which
            # starts exactly there, is untouched; and it stops 0.2 mm above the
            # retainer's groove, so the retainer's edge still has an unbroken channel to
            # run in. Those two leave a window 9.3 x 18 mm for a 7.5 x 13 mm plug.
            ap_x0, ap_x1 = -OUTER_W / 2 - 1.0, -CAV_X + 0.01
            body = body.cut(slab(ap_x1 - ap_x0, cy - 9.0, cy + 9.0,
                                 RETAINER_Z + SLIDE_CLEAR + 0.2, -2.2,
                                 x=(ap_x0 + ap_x1) / 2, r=2.0))
        else:
            body = body.cut(rrect(w, 40, 3, DEEPEST_PART_Z - 3, PCB_FRONT_Z, x=cx, y=-OUTER_H / 2 + 10))

    # The card inserts from the bottom edge of the board, so its housing -- which hangs
    # 2.4 mm below the PCB -- needs somewhere to go.
    body = body.cut(rrect(SD_SLOT["x1"] - SD_SLOT["x0"] + 6, 30, 2, -8.2, -4.6,
                          x=(SD_SLOT["x0"] + SD_SLOT["x1"]) / 2, y=-OUTER_H / 2 + 8))

    # Close the top of the slot behind where the retainer's plate will sit. The board
    # only needs z 0..-10.92 to come down, and the retainer's plate and grooves only
    # -11.7..-15.3, so the 4.7 mm behind that is dead space -- and leaving it open would
    # put a 5 mm slot across the top face. Filling it from this side instead of with a
    # deeper flange is what lets the retainer print lying flat.
    body = body.union(slab(2 * CAV_X, CAV_Y1, OUTER_H / 2, -INNER_DEPTH,
                           RETAINER_Z - RETAINER_T - SLIDE_CLEAR))

    # The front datum: two full-height ribs bearing on the PCB's front face, in the
    # strips outboard of the module. These are what the four screw bosses used to do.
    for sx in (-1, 1):
        x0, x1 = sx * RIB_X[0], sx * CAV_X
        body = body.union(slab(abs(x1 - x0), FLOOR_Y, CAV_Y1, PCB_FRONT_Z, LEDGE_Z + 0.01,
                               x=(x0 + x1) / 2))
    return body


# --------------------------------------------------------------------------- the retainer
def retainer():
    """Drops into the open top after the board and holds it against the front ribs.

    It carries 31 % of the display's weight: the case leans back 18 degrees, so gravity
    presses the board against these ribs and shears the other 95 % down into the cavity
    floor. That is why four narrow ribs are enough and why nothing has to grip.
    """
    # The plate, sized to run in the side grooves.
    r = slab(2 * GROOVE_X, FLOOR_Y, CAV_Y1, RETAINER_Z - RETAINER_T, RETAINER_Z)

    # Ribs forward onto the PCB's back face, one in each measured clear corridor.
    for x, w in RETAINER_RIBS:
        r = r.union(slab(w, FLOOR_Y, CAV_Y1, RETAINER_Z, PCB_BACK_Z, x=x))

    # Lighten the plate: it only has to stop the board moving back, so the material
    # between the ribs costs filament and print time and does nothing. The windows also
    # give cables a way through. Each is inset 8 mm from its neighbouring ribs and
    # 10 mm from the floor and the flange, which leaves a frame around the whole plate.
    edges = [-GROOVE_X] + [x for x, _ in RETAINER_RIBS] + [GROOVE_X]
    for a, b in zip(edges, edges[1:]):
        x0, x1 = a + 8.0, b - 8.0
        if x1 - x0 < 10.0:
            continue
        r = r.cut(slab(x1 - x0, FLOOR_Y + 10, CAV_Y1 - 10,
                       RETAINER_Z - RETAINER_T - 1, RETAINER_Z + 1, x=(x0 + x1) / 2, r=4.0))

    # Top flange: fills the slot the board came in through, stepped to match it, so the
    # retainer is captured front-to-back at the top as well as by its grooves.
    fy0, fy1 = CAV_Y1, OUTER_H / 2
    r = r.union(slab(2 * GROOVE_X, fy0, fy1, RETAINER_Z - RETAINER_T, RETAINER_Z))
    r = r.union(slab(2 * CAV_X, fy0, fy1, RETAINER_Z - RETAINER_T, LEDGE_Z))
    r = r.union(slab(GLASS_W + 2 * CLEAR, fy0, fy1, LEDGE_Z, 0))

    # And the lip that closes the gap above the glass. It starts 0.23 mm above the
    # module's top edge and stops 1.3 mm in front of the PCB, so it hides the gap
    # without touching the display at all.
    r = r.union(slab(GLASS_W + 2 * CLEAR, TOP_LIP_Y, CAV_Y1, TOP_LIP_Z, 0))

    # Match the shell's chamfer where the two meet along the top front edge.
    return r.faces(">Z").edges(">Y").chamfer(EDGE_CHAMFER)


# ----------------------------------------------------------------------------- placement
def body_to_world():
    """Location that tilts the shell back by TILT_DEG and sets it on the stand base."""
    t = math.radians(TILT_DEG)
    y_loc, z_loc = -OUTER_H / 2, BACK_Z
    lowest_z = y_loc * math.cos(t) + z_loc * math.sin(t)
    front_bottom_y = y_loc * math.sin(t)
    dz = BASE_T - lowest_z
    dy = 12.0 - front_bottom_y          # front-bottom edge 12 mm behind the base's front
    return t, dy, dz


def place(wp):
    """Rotate/translate a body-local Workplane into the world frame."""
    t, dy, dz = body_to_world()
    s = wp.rotate((0, 0, 0), (1, 0, 0), 90)        # (X, Y, Z) -> (X, -Z, Y)
    s = s.rotate((0, 0, 0), (1, 0, 0), -TILT_DEG)  # lean the top back (toward +y)
    return s.translate((0, dy, dz))


def local_to_world(X, Y, Z):
    t, dy, dz = body_to_world()
    y, z = -Z, Y
    return (X, y * math.cos(t) + z * math.sin(t) + dy, -y * math.sin(t) + z * math.cos(t) + dz)


# --------------------------------------------------------------------------- the stand
def stand(shell_world):
    """Sloped plate, cheeks, base and ballast well.

    Unions into the shell: one piece, nothing to fasten. No bosses any more -- the four
    M3 x 12 that used to hold the two parts together have nothing left to do.
    """
    plate_y0, plate_y1 = -OUTER_H / 2 + 2, 50.0
    plate = (cq.Workplane("XY").workplane(offset=BACK_Z - STAND_PLATE_T)
             .center(0, (plate_y0 + plate_y1) / 2).rect(STAND_W, plate_y1 - plate_y0)
             .extrude(STAND_PLATE_T))
    # Openings for cables and a hand. The plate runs out through its own top edge so it
    # prints without a long bridge.
    plate = plate.cut(rrect(PCB_W - 10, 200, 6, BACK_Z - 10, BACK_Z + 1,
                            x=0, y=-50 + 100))
    plate = plate.cut(rrect(20, 26, 4, BACK_Z - 10, BACK_Z + 1, x=64, y=-4))
    plate_w = place(plate)

    base = cq.Workplane("XY").box(OUTER_W, BASE_DEPTH, BASE_T, centered=(True, False, False))

    # The shell's underside lies only 18 degrees off horizontal, so printed base down it
    # is a 72 degree overhang leaning out over a wedge of empty air 22 mm deep and 7 mm
    # tall. Fill that wedge instead of supporting it: cut a block to the shell's outer
    # envelope (not to the shell itself, which is hollow and open at the top -- cutting
    # to that would leave the block standing in the board cavity).
    envelope = place(rrect(OUTER_W, OUTER_H, OUTER_R, BACK_Z, 0))
    ramp = (cq.Workplane("XY").box(OUTER_W, 24, 8.0, centered=(True, False, False))
            .translate((0, 11.0, BASE_T - 0.01)).cut(envelope))

    top_back = local_to_world(0, plate_y1, BACK_Z - STAND_PLATE_T)
    bot_back = local_to_world(0, plate_y0, BACK_Z - STAND_PLATE_T)
    cheeks = None
    for sx in (-1, 1):
        x0 = sx * (STAND_W / 2 + CHEEK_T / 2)
        pts = [(bot_back[1] - 8, BASE_T - 0.01), (top_back[1], top_back[2]),
               (top_back[1] + 6, top_back[2] - 4), (BASE_DEPTH - 2, BASE_T - 0.01)]
        prof = (cq.Workplane("YZ").workplane(offset=x0 - CHEEK_T / 2).polyline(pts).close()
                .extrude(CHEEK_T))
        cheeks = prof if cheeks is None else cheeks.union(prof)
    brace = (cq.Workplane("XY").box(STAND_W, 4, 22, centered=(True, False, False))
             .translate((0, BASE_DEPTH - 4, BASE_T - 0.01)))

    # The well in the rear of the base, in two compartments behind one 4 mm divider:
    #
    #   ballast  x -43..63   fill with steel washers, coins or fishing weights and seal
    #                        with tape or a little glue. This is what stops the case
    #                        tipping or sliding when the screen is tapped.
    #   sensor   x -74..-47  the BME280 sits here, vented straight out of the back of
    #                        the base, open at the top so its wires drop in.
    #
    # The ballast compartment is EXACTLY the well that was here before. The bay is new
    # territory: the well grew 33 mm to the left, into base that was solid, rather than
    # taking a slice out of the ballast -- which would have cost about a quarter of the
    # weight the case depends on for stability.
    #
    # It replaces the vented box that used to stand at the rear-left corner, deleted on
    # 2026-12-05 because its interior cut through the left cheek and left the top of
    # that buttress bridging over the void. Nothing bridges anything here: both
    # compartments are open-topped boxes growing off the bed, and the vents are slots
    # through vertical walls.
    well_y0, well_y1 = BASE_DEPTH - 52, BASE_DEPTH - 8
    ballast_x, bay_x = (-43.0, 63.0), (-74.0, -47.0)
    well_h = 14.0

    def compartment(x0, x1):
        return (cq.Workplane("XY")
                .box(x1 - x0, well_y1 - well_y0 - 4, well_h + 1, centered=False)
                .translate((x0, well_y0 + 2, BASE_T + 0.5)))

    well_outer = (cq.Workplane("XY")
                  .box((ballast_x[1] + 2) - (bay_x[0] - 2), well_y1 - well_y0, well_h,
                       centered=False)
                  .translate((bay_x[0] - 2, well_y0, BASE_T - 0.01)))
    well_inner = compartment(*ballast_x).union(compartment(*bay_x))

    # Vents for the bay, out through the back of the base: they cross the bay's own rear
    # wall, the gap behind it and the rear brace, so the sensor sees room air and not
    # the air the electronics have warmed. 120 mm^2 of opening, in 3 mm slots so each
    # one is a trivial bridge.
    for i in range(5):
        v = (cq.Workplane("XY").box(3, 14, 8, centered=False)
             .translate((bay_x[0] + 2.5 + i * 5.0, well_y1 - 2, BASE_T + 3)))
        well_inner = well_inner.union(v)

    notch = (cq.Workplane("XY").box(16, 10, 12, centered=(True, False, False))
             .translate((60, BASE_DEPTH - 6, BASE_T - 0.02)))

    s = (base.union(ramp).union(plate_w).union(cheeks).union(brace).union(well_outer)
         .cut(well_inner).cut(notch))
    s = s.cut(shell_world)          # never intrude on the shell or its cavity
    for fx in (-OUTER_W / 2 + 10, OUTER_W / 2 - 10):
        for fy in (10, BASE_DEPTH - 10):
            s = s.cut(cyl(10.6, -0.01, 0.8, fx, fy))
    return s


def whole_body():
    """The single printed part: shell and stand, merged."""
    sh = shell()
    sh_w = place(sh)
    return sh_w.union(stand(sh_w)), sh


# ----------------------------------------------------------------------------- checks
def load_board(step_path):
    """Elecrow's assembly, with their acrylic case dropped, in body-local coords."""
    model = cq.importers.importStep(str(step_path))
    keep = []
    for s in model.solids().vals():
        b = s.BoundingBox()
        if abs(b.xlen - 184.0) < 0.6 and abs(b.ylen - 108.4) < 0.6:
            continue                                   # acrylic plate
        if abs(b.xlen - 4.74) < 0.3 and abs(b.ylen - 4.74) < 0.3:
            continue                                   # acrylic corner spacer
        keep.append(s)
    board = cq.Workplane(obj=keep[0])
    for s in keep[1:]:
        board = board.union(cq.Workplane(obj=s))
    # Measured origin of the untransformed assembly: module centre (-0.14, -2.635),
    # glass front at Z = +0.32.
    return board.translate((0.14, 2.635, -0.32)).val()


def overlap(solid_a, solid_b):
    """Interference between two solids as (mean penetration in mm, volume, bbox).

    Coincident faces are the point of this design -- a rib bearing on the PCB shares a
    face with it -- and OCC hands a shared face back as a sliver with a small non-zero
    volume. Judging that by volume alone is useless: 5 mm^3 spread over a 180 x 8 mm
    face is 3 microns of nothing, while 0.4 mm^3 over 4 x 2 mm is real. So divide by
    the sliver's own largest face to get a depth, and compare that.
    """
    inter = solid_a.intersect(solid_b)
    try:
        bb = inter.BoundingBox()
    except Exception:
        return 0.0, 0.0, None            # empty: OCC raises rather than returning null
    vol = inter.Volume()
    dims = sorted((bb.xlen, bb.ylen, bb.zlen))
    face = dims[1] * dims[2]
    return (vol / face if face > 1e-9 else vol), vol, bb


CONTACT = 0.02          # mm: below this an "overlap" is two surfaces touching


def report(label, solid_a, solid_b):
    depth, vol, bb = overlap(solid_a, solid_b)
    if bb is None:
        print(f"  {label}: clear")
        return 0.0
    if depth < CONTACT:
        print(f"  {label}: contact only ({vol:.2f} mm^3 over {bb.xlen:.1f} x "
              f"{bb.ylen:.1f} x {bb.zlen:.1f} mm, {depth * 1000:.1f} um deep)")
        return 0.0
    print(f"  {label}: OVERLAP {depth:.3f} mm deep, {vol:.1f} mm^3  "
          f"X {bb.xmin:.2f}..{bb.xmax:.2f}  Y {bb.ymin:.2f}..{bb.ymax:.2f}  "
          f"Z {bb.zmin:.2f}..{bb.zmax:.2f}")
    return depth


def check_against_model(step_path, sh, ret, body):
    board = load_board(step_path)
    bb = board.BoundingBox()
    print(f"\nboard in body coords: X {bb.xmin:.2f}..{bb.xmax:.2f}  "
          f"Y {bb.ymin:.2f}..{bb.ymax:.2f}  Z {bb.zmin:.2f}..{bb.zmax:.2f}")

    bad = 0.0
    print("assembled:")
    bad += report("shell vs board", sh.val(), board)
    # The stand is unioned into the shell and only cut back to the shell's outer
    # envelope, so check the finished part, not just the shell it was built from.
    bad += report("whole body vs board", body.val(), place(cq.Workplane(obj=board)).val())
    bad += report("retainer vs board", ret.val(), board)
    bad += report("shell vs retainer", sh.val(), ret.val())

    # Can a plug get in? The envelope of a right-angle USB-C plug, pushed from 25 mm
    # outside the wall until it is home against the receptacle's face. v1 of this case
    # cut the wall at the battery socket instead and nobody noticed until it was
    # printed, so this is checked now rather than reasoned about.
    u = EDGE_OPENINGS[0]
    cy, axis = (u["y0"] + u["y1"]) / 2, (u["z0"] + u["z1"]) / 2
    plug = rrect(PLUG_REACH, PLUG_W, 2.0, axis - PLUG_T / 2, axis + PLUG_T / 2,
                 x=u["x0"] - PLUG_REACH / 2, y=cy).val()
    print(f"{u['what']}: receptacle face x {u['x0']:.2f}, axis y {cy:.2f} z {axis:.2f}; "
          f"plug envelope {PLUG_W:.0f} x {PLUG_T:.1f} mm, {PLUG_REACH:.0f} mm of it")
    bad += report("plug envelope vs body", body.val(), plug)

    # The left cheek used to be cut through by the sensor pocket's interior, which left
    # its top bridging over the void. Sample columns up it and count the PIECES the
    # column breaks into: one piece means material all the way from the bed, two or more
    # means a void with printed plastic over it. (Comparing volume against the column's
    # height does not work here -- the cheek's top face is a 69 degree slope, so a
    # column always loses a wedge and always looks short.)
    print("left cheek, continuity from the bed up (0.6 mm columns):")
    for sy in (88.0, 96.0, 104.0, 110.0):
        col = cq.Workplane().box(0.6, 0.6, 400).translate((-82.5, sy, 200)).val()
        pieces = body.val().intersect(col).Solids()
        if not pieces:
            print(f"   y {sy:5.0f}: nothing there")
            continue
        zs = sorted((p.BoundingBox().zmin, p.BoundingBox().zmax) for p in pieces)
        if len(pieces) == 1:
            print(f"   y {sy:5.0f}: one piece, z {zs[0][0]:5.1f}..{zs[0][1]:5.1f}  supported")
        else:
            voids = ", ".join(f"z {a[1]:.1f}..{b[0]:.1f}" for a, b in zip(zs, zs[1:]))
            print(f"   y {sy:5.0f}: {len(pieces)} pieces -- OVERHANG over {voids}")
            bad += 1.0

    # The sensor bay has to be an actual cavity with an actual path to room air, so
    # check both rather than trusting the booleans: the bay's own volume must be empty,
    # and a rod must run from outside the back of the base into it through a vent.
    bay = rrect(27.0, 40.0, 0, BASE_T + 0.5, BASE_T + 14.0, x=-60.5, y=85.0).val()
    bay_rod = rrect(1.0, 18.0, 0, 11.0, 13.0, x=-70.0, y=112.0).val()
    print("sensor bay:")
    bad += report("bay cavity is clear", body.val(), bay)
    bad += report("vent to room air is clear", body.val(), bay_rod)

    # Lowering the board in: it travels straight down the track, so sample the path.
    print("lowering the board in (straight down, from clear of the top face):")
    worst = 0.0
    for dy in (120, 100, 80, 60, 40, 20, 10, 5, 2, 0):
        moved = board.moved(cq.Location(cq.Vector(0, dy, 0)))
        depth, vol, _ = overlap(sh.val(), moved)
        v = 0.0 if depth < CONTACT else depth
        worst = max(worst, v)
        print(f"   {dy:4.0f} mm above seated: "
              f"{'clear' if v == 0 else f'OVERLAP {depth:.2f} mm deep, {vol:.0f} mm^3'}")
    bad += worst

    # Then the retainer, with the board already in place.
    print("dropping the retainer in afterwards:")
    worst = 0.0
    for dy in (120, 100, 80, 60, 40, 20, 10, 5, 2, 0):
        moved = ret.val().moved(cq.Location(cq.Vector(0, dy, 0)))
        v, worst_vol = 0.0, 0.0
        for other in (board, sh.val()):
            depth, vol, _ = overlap(other, moved)
            if depth >= CONTACT and depth > v:
                v, worst_vol = depth, vol
        worst = max(worst, v)
        print(f"   {dy:4.0f} mm above seated: "
              f"{'clear' if v == 0 else f'OVERLAP {v:.2f} mm deep, {worst_vol:.0f} mm^3'}")
    bad += worst
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", help="path to Elecrow's CrowPanel 7.0 .stp for a clearance check")
    args = ap.parse_args()
    OUT.mkdir(exist_ok=True)

    body, sh = whole_body()
    ret = retainer()
    # Exported as modelled, which is also how it prints: the plate's back face is the
    # lowest thing on it, so it lies flat with the ribs and the flange growing upward.
    # The only overhang is the 2.1 mm the bezel lip cantilevers off the flange.
    for name, part in (("body", body), ("retainer", ret)):
        cq.exporters.export(part, str(OUT / f"{name}.stl"), tolerance=0.05, angularTolerance=0.1)
        cq.exporters.export(part, str(OUT / f"{name}.step"))
        bb = part.val().BoundingBox()
        print(f"{name}: {bb.xlen:.1f} x {bb.ylen:.1f} x {bb.zlen:.1f} mm, "
              f"volume {part.val().Volume() / 1000:.0f} cm^3")

    # Out of out/ and into out/views: only printable parts belong beside the parts.
    # The body is already exported in the frame it is assembled and printed in, so only
    # the retainer needs a second copy, moved into its fitted position, to draw with.
    VIEWS.mkdir(exist_ok=True)
    cq.exporters.export(body.union(place(ret)), str(VIEWS / "assembly.step"))
    cq.exporters.export(place(ret), str(VIEWS / "retainer_fitted.stl"), tolerance=0.1)

    print("fasteners required: none")
    print(f"front ribs bear on the PCB at x +/-{RIB_X[0]:.1f}..{CAV_X:.2f}, z {PCB_FRONT_Z}")
    print("retainer ribs bear on the PCB back at z " + str(PCB_BACK_Z) + ", x " +
          ", ".join(f"{x:+.1f} ({w:.0f} mm wide, corridor {c0:+.0f}..{c1:+.0f})"
                    for (x, w), (c0, c1) in zip(RETAINER_RIBS, CORRIDORS)))
    print(f"board front-to-back play once assembled: {SLIDE_CLEAR:.2f} mm")
    print(f"clearance behind tallest parts: {DEEPEST_PART_Z - RETAINER_Z:.2f} mm "
          f"(deepest part {DEEPEST_PART_Z}, retainer plate front face {RETAINER_Z})")
    if args.check:
        bad = check_against_model(args.check, sh, ret, body)
        print(f"\n{'ALL CLEAR' if bad == 0 else 'PROBLEMS ABOVE'}")


if __name__ == "__main__":
    main()
