# Dam speedboat

Solo Dam. Retail left the hull (`PspeedboatZ`), an unused pad on the north
jetty, and the island across the reservoir, and never the ride. This is that
ride, the same check as GEVR PC vr456.9.

The hull is **1.75×** the retail prop scale (larger than stock, not double).
It sits just off the north jetty, nosed at the island pad: the standable pad
farthest across the level, and the unused pad on this side of the water when
one is as far out as the docks.

- **Board:** from the jetty, reach over the hull's edge and grip, or press **B**
  standing within about 3.5 m of it.
- **Ride:** the left (move) stick drives: up goes ahead, left and right steer, in
  VR and on the 2D screen. Walking does not carry you off the deck. The hull
  floats a tenth of its height in the water and stops at the jetty and the docks.
- **Step off:** grip (or **B**) once the hull is near the island landing or back
  at the jetty. Mid-crossing you stay aboard. With **Grip to use** on (Gestures),
  B is left to its own job and only the grip boards and steps off.
- **Hull lost:** the hull is a normal prop (1000 health). If it is destroyed
  or removed while you ride, you land back on the north jetty.

Multiplayer does not spawn it, nor a Goldfinger 64 or Tomorrow Never Dies
campaign (their own levels sit in Dam's slot). The island's floor only covers part of the
ground there, which is how the stage was left; the landing is that pad.

On the retail Dam the picker takes jetty pad 238 (unused, at the waterline)
and an island pad about 300 m across on the patch of floor under pads 79-81,
which has no tile link to the rest of the stage. A pad counts only with floor
under it at its height: the hut's pads 259-268 name tiles but stand over the
water, and the landing was one of them until #247 (the player stepped off onto
nothing and could not move). Stepping off puts Bond on the floor found under
the landing pad.

**What is seen from the island (#448).** The island is a room of its own (81)
with no portal, and the level's list of what each room sees names it only as
something to see from the lake and the dam, never as a place to look from:
retail Bond was never there. So with the original art he saw the island and
nothing else, no water, no mountains, no dam, and the same all the way back,
because the boat keeps the last floor's room over open water. It was so from
the ride's first version to v0.6.7; the XBLA art draws its rooms by their own
reach and did not show it. Now a room nothing leads out of is looked out of
from the room that sees it (the lake, 71), and drawn as well: the rule is for
any level (`port/src/gevr_viewroom.c`, `bg.c` `gevrFindLoneRooms`), and on
the retail ROM finds only this one and Depot's shut closet.
`test_viewroom.py` runs it over every level; `test_dam_boat_play.py` rides
there and back and looks at pictures, which it did not before.
`GEVR_GE_ROM=<ge.z64> python port/tests/test_speedboat.py` checks that choice
on the player's own ROM.
