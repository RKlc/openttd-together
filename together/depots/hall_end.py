#!/usr/bin/env python3
"""The end of the hall that two graphics sets of the CZTR Team build together, out of nothing but the pictures of one of them:

    uv run --with pillow --with numpy python3 hall_end.py <CZTR_Rails.grf, version 2.2.4> <out/CZTR_Rails_hall_end.grf>

CZTR Rails draws the hall for trains as one long building over two tiles and shows of it, for a depot, the half with the gate. CZTR Rail addons has the other half as
an object, "Prague South Depot", which was made to stand behind a gate that faces the viewer. Behind a gate that faces away it stands in front, and there the building
is cut open, right through a skylight. For that place the program draws these two pictures instead of the object's (src/whole_depot.cpp): the half of the building with
its gate towards the viewer, and where the gate was, the long wall of the building seen the other way round.

The order in the file is that of the two views of the object: the building that runs from north-east to south-west, then the one from north-west to south-east.
How the pictures are read, written and measured: grf.py.
"""
import sys
import numpy as np
from grf import Set, write, X, Y
CZTR_RAILS, HALL = "481fc51ba37508dd84164f5f9d0306b8", 1999                      # the fingerprint of version 2.2.4, and the number of the first picture of the hall
OBJECT = (6, 12)                                                                 # the place of the object's own picture in the tile
def closed(front, side, s):
    """front: the half with the gate; side: the building the other way round, whose long wall stands where the gate is; s: 1 or -1, to which side the gate looks"""
    x = X * s; wide = x[(front[..., 3] > 200) & (x > 60)].max()                   # where the building ends on that side
    out = np.where(((x > 3) & (Y + .5 * x > 45))[..., None], np.where((x <= wide)[..., None], side, 0), front).astype(np.uint8)
    out[(x > wide - 4) & (Y + .5 * x < 47) & (Y - .5 * x < -83)] = 0; return out
if __name__ == "__main__":
    hall = Set(sys.argv[1], CZTR_RAILS).depot(HALL); sw, se = hall["SW"][1], hall["SE"][1]; write(sys.argv[2], [(closed(sw, se, -1), OBJECT), (closed(se, sw, 1), OBJECT)])
