#!/usr/bin/env python3
"""
Old Man Weather - 3D-printed tabletop case for the
Waveshare ESP32-S3-Touch-LCD-7B (7", 1024x600).

Two printed parts:
  1. front_tray  - holds the display with its glass flush to the front. Four M3 x 20
                   screws go through the back into the display frame's threaded tabs.
  2. stand       - sloped tabletop stand (18 deg tilt) with a ballast well and a vented
                   pocket for the BME280, away from the electronics' heat.

All display geometry comes from Waveshare's STEP model (hardware/dimensions in
github.com/waveshareteam/ESP32-S3-Touch-LCD-7B) and its dimension drawing.

Coordinates (tray "local"): X to the viewer's right, Y up the screen, Z toward the
viewer; Z = 0 is the front face of the glass, the glass is centred on X = Y = 0.

Usage:
    pip install cadquery
    python3 case.py                         # writes STL + STEP into ./out
    python3 case.py --check board.stp       # also checks clearances against the model
Change parameters below (tilt, wall, screw length...) and re-run.
"""
import argparse
import math
from pathlib import Path

import cadquery as cq

# ----------------------------------------------------------------------------- display
# Elecrow CrowPanel ESP32 HMI 7.0" (DIS08070H). Every number below was measured from
# Elecrow's own STEP assembly (3D file/3D_File_CrowPanel_7.0-ESP32_HMI-3.0.stp) with
# --check, not read off the outline drawing, whose dimensions are ambiguous about
# whether the mounting holes clear the glass. They do: the holes are at x = +/-87 and
# the display module stops at +/-82.43.
#
# The module is a bonded glass + metal frame 6.35 mm thick, with square corners -- no
# corner radius, unlike the Waveshare's R7.88.
GLASS_W, GLASS_H, GLASS_R, GLASS_T = 164.86, 100.55, 0.0, 6.35
# Rear of the display module behind the glass border, local coords
MODULE = dict(x0=-82.43, x1=82.43, y0=-50.27, y1=50.27)
# Four plain 3.2 mm holes through the PCB on a 174 x 97 grid. Unlike the Waveshare,
# these are NOT threaded frame tabs: nothing on this board takes a thread, so the
# screws come in from the back, through the PCB, and self-tap into bosses in the tray.
MOUNT_HOLES = [(-87.0, -48.21), (-87.0, 48.79), (87.0, -48.21), (87.0, 48.79)]
PCB = dict(x0=-90.5, x1=90.5, y0=-51.71, y1=52.29)
PCB_FRONT_Z = -3.8              # the face the board is clamped against
PCB_BACK_Z = -7.4
DEEPEST_PART_Z = -10.93         # tallest connectors, with Elecrow's acrylic spacers ignored
# Connectors, by the edge they face. USB-C is on the LEFT edge here, not the right.
USB_PORTS = [dict(edge="left", x0=-90.11, x1=-81.41, y0=-32.68, y1=-24.68),
             dict(edge="bottom", x0=41.06, x1=49.06, y0=-51.53, y1=-42.83)]
# HY2.0 headers (I2C for the BME280, UART, GPIO) all sit along the TOP edge.
HEADERS = [(-17.86, -5.86), (14.14, 26.14), (46.14, 58.14)]
HEADERS_Y = 51.99
SD_SLOT = dict(x0=-63.61, x1=-52.61, y_bottom=-54.10)  # card inserts from the bottom edge

# ----------------------------------------------------------------------------- case
CLEAR = 0.35        # gap around the glass
WALL = 4.0          # side wall
LEDGE = 3.0         # glass rests on this ledge (inside the black border)
# How deep the locating lip reaches behind the glass front. NOT the module thickness:
# in Elecrow's STEP the display module and the PCB interpenetrate (their model does not
# cut the board where the module sits), so a lip set to the module's 6.35 mm reaches
# 2.55 mm into the PCB and collides with it. The module is only about 3 mm proud of the
# board anyway, and it is the four screws through the PCB that actually hold it -- the
# lip only locates it and keeps the front faces flush.
LEDGE_Z = -3.0
INNER_DEPTH = 20.0  # glass front to inside of back wall (deepest part is -10.93)
BACK_T = 3.0
EDGE_CHAMFER = 1.0

# How the board is held. The display module stops at x = +/-82.43 but the PCB runs to
# +/-90.5, so at the mounting holes (x = +/-87) the space in FRONT of the board is
# empty. The bosses fill exactly that space and the screws come from behind, through
# the PCB, into them -- tightening pulls the module forward onto the locating lip.
#
# That space is only PCB_FRONT_Z..0 deep, so thread engagement is about 3 mm. Four M3
# in PETG will hold a 300 g assembly, but heat-set inserts are the better answer if the
# unit will be opened often; see FRONT_SKIN.
FRONT_SKIN = 0.8            # material left in front of the pilot hole, never broken through
SCREW_LEN = 6.0             # M3 x 6: 3.6 mm of PCB plus 2.4 mm into the boss
BOARD_BOSS_D = 8.0
BOARD_PILOT_D = 2.7         # self-tapping pilot for M3 in PLA/PETG
SCREW_CLEAR_D = 3.4
HEAD_D = 6.4

STAND_BOSSES = [(-70, -42), (-70, 42), (70, -42), (70, 42)]
BOSS_D, BOSS_H, PILOT_D = 9.0, 8.0, 2.7   # M3 x 12 self-tapping into PLA/PETG

TILT_DEG = 18.0             # screen leans back this much from vertical
STAND_W = 160.0
STAND_PLATE_T = 4.0
BASE_T = 5.0
BASE_DEPTH = 115.0
CHEEK_T = 5.0

OUT = Path(__file__).resolve().parent / "out"

# The PCB is wider than the display module here (181 vs 164.86), so the shell is sized
# by the board, not the glass. Sizing it by the glass put the mounting bosses outside
# the side walls and made the cavity narrower than the board.
PCB_W = PCB["x1"] - PCB["x0"]
PCB_H = PCB["y1"] - PCB["y0"]
OUTER_W = max(GLASS_W, PCB_W) + 2 * (CLEAR + WALL)
OUTER_H = max(GLASS_H, PCB_H) + 2 * (CLEAR + WALL)
OUTER_R = 6.0                       # the shell's own corner radius; the module is square
BACK_Z = -(INNER_DEPTH + BACK_T)


def rrect(w, h, r, z0, z1, x=0.0, y=0.0):
    """Rounded rectangle prism from z0 to z1 (z0 < z1).

    r <= 0 gives a square-cornered prism: the CrowPanel module has no corner radius,
    and OCC refuses a zero or negative fillet rather than ignoring it.
    """
    s = (cq.Workplane("XY").workplane(offset=z0).center(x, y)
         .rect(w, h).extrude(z1 - z0))
    return s.edges("|Z").fillet(r) if r > 0.01 else s


def cyl(d, z0, z1, x, y):
    return cq.Workplane("XY").workplane(offset=z0).center(x, y).circle(d / 2).extrude(z1 - z0)


def front_tray():
    body = rrect(OUTER_W, OUTER_H, OUTER_R, BACK_Z, 0)
    body = body.faces(">Z").edges().chamfer(EDGE_CHAMFER)
    # Three stacked pockets, front to back:
    #   1. the window the user sees through, which leaves a LEDGE-wide lip the module's
    #      border rests against -- the front faces end up flush, with nothing proud of
    #      the glass for a finger to catch on;
    #   2. the module pocket, which the display drops into from behind;
    #   3. the board cavity, wider than both, because the PCB overhangs the module by
    #      8 mm on each side and that is where the mounting holes live.
    body = body.cut(rrect(GLASS_W - 2 * LEDGE, GLASS_H - 2 * LEDGE, max(GLASS_R - LEDGE + 1.5, 0),
                          -INNER_DEPTH, 1))
    body = body.cut(rrect(GLASS_W + 2 * CLEAR, GLASS_H + 2 * CLEAR, GLASS_R + CLEAR, LEDGE_Z, 1))
    body = body.cut(rrect(PCB_W + 2 * CLEAR, PCB_H + 2 * CLEAR, 2.0,
                          -INNER_DEPTH, LEDGE_Z))

    # Service opening over the board (cables, card, headers). It stops short of the
    # mounting bosses at x = +/-87 so they still have material to stand on.
    opening = rrect(150, 78, 6, BACK_Z - 1, -INNER_DEPTH + 0.01, x=0, y=-2)
    body = body.cut(opening)

    # USB-C is on the LEFT edge of this board and the second port on the BOTTOM edge,
    # so both get a slot through the side wall rather than the back.
    for u in USB_PORTS:
        cx, cy = (u["x0"] + u["x1"]) / 2, (u["y0"] + u["y1"]) / 2
        w = (u["x1"] - u["x0"]) + 8
        h = (u["y1"] - u["y0"]) + 8
        if u["edge"] == "left":
            body = body.cut(rrect(40, h, 3, DEEPEST_PART_Z - 3, PCB_FRONT_Z, x=-OUTER_W / 2 + 10, y=cy))
        else:
            body = body.cut(rrect(w, 40, 3, DEEPEST_PART_Z - 3, PCB_FRONT_Z, x=cx, y=-OUTER_H / 2 + 10))

    # The card inserts from the bottom edge, so it needs its own slot to clear.
    body = body.cut(rrect(SD_SLOT["x1"] - SD_SLOT["x0"] + 6, 30, 2, -8.2, -4.6,
                          x=(SD_SLOT["x0"] + SD_SLOT["x1"]) / 2, y=-OUTER_H / 2 + 8))

    # Bosses, in the empty space in front of the board at x = +/-87. They bridge from
    # the PCB's front face up to the tray's own front wall, which the board cavity cut
    # left standing from LEDGE_Z forward.
    for x, y in MOUNT_HOLES:
        body = body.union(cyl(BOARD_BOSS_D, PCB_FRONT_Z, LEDGE_Z + 0.01, x, y))
        body = body.cut(cyl(BOARD_PILOT_D, PCB_FRONT_Z - 0.01, -FRONT_SKIN, x, y))

    # Bosses the stand screws into.
    for x, y in STAND_BOSSES:
        body = body.union(cyl(BOSS_D, -INNER_DEPTH - 0.01, -INNER_DEPTH + BOSS_H, x, y))
        body = body.cut(cyl(PILOT_D, BACK_Z - 1, -INNER_DEPTH + BOSS_H - 1.5, x, y))
    return body


# ----------------------------------------------------------------------------- placement
def tray_to_world():
    """Location that tilts the tray back by TILT_DEG and sets it on the stand base.

    World frame: x right, y toward the back, z up.  Local +Z (toward viewer) maps to
    (0, -cos t, sin t); local +Y (screen up) maps to (0, sin t, cos t).
    """
    t = math.radians(TILT_DEG)
    # Lowest point of the tilted tray is its bottom-back edge.
    y_loc, z_loc = -OUTER_H / 2, BACK_Z
    lowest_z = y_loc * math.cos(t) + z_loc * math.sin(t)
    front_bottom_y = -(0 * math.cos(t)) + y_loc * math.sin(t)
    dz = BASE_T - lowest_z
    dy = 12.0 - front_bottom_y          # front-bottom edge 12 mm behind the base's front edge
    return t, dy, dz


def place(wp):
    """Rotate/translate a tray-local Workplane into the world frame."""
    t, dy, dz = tray_to_world()
    # Local->world: (X, Y, Z) -> (X, Y sin t - Z cos t, Y cos t + Z sin t).
    # As a rotation: first map local (X,Y,Z) -> (X, -Z, Y) [rotate -90 about X... done below],
    # then tilt back by t about X.
    s = wp.rotate((0, 0, 0), (1, 0, 0), 90)       # (X, Y, Z) -> (X, -Z, Y)
    s = s.rotate((0, 0, 0), (1, 0, 0), -TILT_DEG)  # lean the top back (toward +y)
    return s.translate((0, dy, dz))


def local_to_world(X, Y, Z):
    t, dy, dz = tray_to_world()
    y = -Z
    z = Y
    # rotate by -t about x: y' = y cos(-t) - z sin(-t), z' = y sin(-t) + z cos(-t)
    return (X, y * math.cos(t) + z * math.sin(t) + dy, -y * math.sin(t) + z * math.cos(t) + dz)


def stand(tray_world):
    # Sloped plate directly behind the tray back (built in tray-local coordinates).
    plate_y0, plate_y1 = -OUTER_H / 2 + 2, 50.0
    plate = (cq.Workplane("XY").workplane(offset=BACK_Z - STAND_PLATE_T)
             .center(0, (plate_y0 + plate_y1) / 2).rect(STAND_W, plate_y1 - plate_y0).extrude(STAND_PLATE_T))
    # Openings matching the tray's service opening and USB slot (cables + SD access).
    # The service opening runs out through the top edge so the plate prints without a
    # long bridge.
    plate = plate.cut(rrect(PCB["x1"] - PCB["x0"] + 4, 200, 6, BACK_Z - 10, BACK_Z + 1,
                            x=(PCB["x0"] + PCB["x1"]) / 2, y=-50 + 100))
    plate = plate.cut(rrect(20, 26, 4, BACK_Z - 10, BACK_Z + 1, x=64, y=-4))
    for x, y in STAND_BOSSES:
        plate = plate.cut(cyl(3.4, BACK_Z - 10, BACK_Z + 1, x, y))
        plate = plate.cut(cyl(6.4, BACK_Z - 10, BACK_Z - 2.0, x, y))   # screw head recess
    plate_w = place(plate)

    # Base plate.
    base = cq.Workplane("XY").box(STAND_W + 2 * CHEEK_T, BASE_DEPTH, BASE_T, centered=(True, False, False))

    # Side cheeks: triangles joining the back of the sloped plate to the base.
    top_back = local_to_world(0, plate_y1, BACK_Z - STAND_PLATE_T)
    bot_back = local_to_world(0, plate_y0, BACK_Z - STAND_PLATE_T)
    cheeks = None
    for sx in (-1, 1):
        x0 = sx * (STAND_W / 2 + CHEEK_T / 2)
        pts = [(bot_back[1] - 8, BASE_T - 0.01), (top_back[1], top_back[2]),
               (top_back[1] + 6, top_back[2] - 4), (BASE_DEPTH - 2, BASE_T - 0.01)]
        prof = (cq.Workplane("YZ").workplane(offset=x0 - CHEEK_T / 2).polyline(pts).close().extrude(CHEEK_T))
        cheeks = prof if cheeks is None else cheeks.union(prof)
    # Short wall joining the cheeks under the sloped plate (stiffness).
    brace = cq.Workplane("XY").box(STAND_W, 4, 22, centered=(True, False, False)).translate((0, BASE_DEPTH - 4, BASE_T - 0.01))

    # Ballast well in the rear of the base: fill with steel washers, coins or fishing
    # weights and seal with tape or a little glue.
    well_outer = cq.Workplane("XY").box(110, 44, 14, centered=(True, False, False)).translate((10, BASE_DEPTH - 52, BASE_T - 0.01))
    well_inner = cq.Workplane("XY").box(106, 40, 14, centered=(True, False, False)).translate((10, BASE_DEPTH - 50, BASE_T + 0.5))

    # Vented BME280 pocket at the rear-left corner, open to room air through slots and
    # closed to the case interior except for a cable hole.
    px0, py0 = -STAND_W / 2 - CHEEK_T, BASE_DEPTH - 32
    pocket_outer = cq.Workplane("XY").box(34, 32, 20, centered=False).translate((px0, py0, BASE_T - 0.01))
    pocket_inner = cq.Workplane("XY").box(26, 26, 30, centered=False).translate((px0 + 3, py0 + 3, BASE_T))  # open top
    vents = None
    for i in range(5):
        v = cq.Workplane("XY").box(10, 2.2, 11, centered=False).translate((px0 - 1, py0 + 5 + i * 4.6, BASE_T + 4))
        vents = v if vents is None else vents.union(v)
    for i in range(5):
        v = cq.Workplane("XY").box(2.2, 10, 11, centered=False).translate((px0 + 5 + i * 5, py0 + 26, BASE_T + 4))
        vents = vents.union(v)

    # Rear notch in the brace for the USB cable.
    notch = cq.Workplane("XY").box(16, 10, 12, centered=(True, False, False)).translate((60, BASE_DEPTH - 6, BASE_T - 0.02))

    s = (base.union(plate_w).union(cheeks).union(brace).union(well_outer).union(pocket_outer)
         .cut(well_inner).cut(pocket_inner).cut(vents).cut(notch))
    s = s.cut(cq.Workplane("XY").box(8, 7, 7).translate((px0 + 34, py0 + 13, BASE_T + 9)))  # cable hole
    # Never intrude on the tray itself.
    s = s.cut(tray_world)
    # Felt/rubber feet recesses (10 mm bumpers) under the four corners.
    for fx in (-STAND_W / 2 + 6, STAND_W / 2 - 6):
        for fy in (10, BASE_DEPTH - 10):
            s = s.cut(cyl(10.6, -0.01, 0.8, fx, fy))
    return s


# ----------------------------------------------------------------------------- checks
def check_against_model(step_path, tray):
    """Collision/clearance report against Elecrow's STEP assembly.

    Elecrow's model is already oriented the way the tray is (X right, Y up the screen,
    Z toward the viewer), so this only has to shift the origin: the glass front face
    becomes Z = 0 and the module is centred on X = Y = 0.

    Their acrylic case plates and its four corner spacers are dropped first. They are
    exactly what this case replaces, and leaving them in would report a collision with
    every wall.
    """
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
    m = board.translate((0.14, 2.635, -0.32))
    bb = m.val().BoundingBox()
    print(f"board in tray coords: X {bb.xmin:.2f}..{bb.xmax:.2f}  "
          f"Y {bb.ymin:.2f}..{bb.ymax:.2f}  Z {bb.zmin:.2f}..{bb.zmax:.2f}")
    inter = tray.val().intersect(m.val())
    vol = inter.Volume() if inter.isValid() else float("nan")
    ib = inter.BoundingBox() if inter.isValid() else None
    # The bosses are meant to touch the PCB's front face. OCC gives a coincident-face
    # intersection a small non-zero volume, so judge it by thickness, not by volume:
    # anything flatter than 10 microns is contact, not interference.
    if ib is not None and ib.zlen < 0.01:
        print(f"tray/board: contact only, at Z = {ib.zmin:.2f} "
              f"(sliver volume {vol:.3f} mm^3, thickness {ib.zlen:.4f} mm). No interference.")
    else:
        print(f"tray/board overlap volume: {vol:.3f} mm^3 (0 = no collision)")
        if ib is not None:
            print(f"  overlap spans X {ib.xmin:.2f}..{ib.xmax:.2f}  "
                  f"Y {ib.ymin:.2f}..{ib.ymax:.2f}  Z {ib.zmin:.2f}..{ib.zmax:.2f}")
    return vol


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", help="path to ESP32-S3-Touch-LCD-7B.stp for a clearance check")
    args = ap.parse_args()
    OUT.mkdir(exist_ok=True)

    tray = front_tray()
    tray_w = place(tray)
    st = stand(tray_w)

    for name, part, orient in (("front_tray", tray, None), ("stand", st, None)):
        cq.exporters.export(part, str(OUT / f"{name}.stl"), tolerance=0.05, angularTolerance=0.1)
        cq.exporters.export(part, str(OUT / f"{name}.step"))
        bb = part.val().BoundingBox()
        print(f"{name}: {bb.xlen:.1f} x {bb.ylen:.1f} x {bb.zlen:.1f} mm, volume {part.val().Volume() / 1000:.0f} cm^3")
    asm = tray_w.union(st)
    cq.exporters.export(asm, str(OUT / "assembly_preview.step"))
    cq.exporters.export(tray_w, str(OUT / "tray_placed.stl"), tolerance=0.1)
    cq.exporters.export(st, str(OUT / "stand_placed.stl"), tolerance=0.1)

    thread = abs(PCB_FRONT_Z) - FRONT_SKIN
    pcb_t = PCB_FRONT_Z - PCB_BACK_Z
    reach = SCREW_LEN - pcb_t
    print(f"board boss: {thread:.1f} mm of thread available in front of the PCB; "
          f"an M3 x {SCREW_LEN:.0f} through a {pcb_t:.1f} mm board reaches {reach:.1f} mm in")
    if reach > thread:
        print(f"  WARNING: that screw is {reach - thread:.1f} mm too long and would break "
              f"through the front face. Use a shorter one or raise FRONT_SKIN.")
    elif reach < 2.0:
        print(f"  WARNING: only {reach:.1f} mm of engagement; use heat-set inserts.")
    print(f"clearance behind tallest parts: {DEEPEST_PART_Z - (-INNER_DEPTH):.1f} mm")
    if args.check:
        check_against_model(args.check, tray)


if __name__ == "__main__":
    main()
