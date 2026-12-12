#pragma once

#include "CityWorld.h"

namespace ww {
// Start and finish above the quay. Positions are in metres, Y up.
// Each hoop faces its incoming leg, including the climb out of the canal.
inline const std::vector<XMFLOAT3> WestCircuit{
    // Under the tram line, then turn left before the beacon.
    {8,96,-231}, {-11,127,-30}, {9,149,124}, {-12,174,280}, {-125,201,399},
    {-349,241,495}, {-513,264,453}, {-676,296,612}, {-625,326,842},

    // Left hairpin around the rain collectors. See the beacon on the way down.
    {-704,354,1048}, {-881,377,1111}, {-1052,387,992}, {-1068,361,756},
    {-928,331,555}, {-800,305,401}, {-855,278,205}, {-1033,248,103},
    {-1250,214,54}, {-1445,182,-42},

    // Descend past the seawall and sweep along the western shoreline.
    {-1598,150,-175}, {-1666,114,-397}, {-1597,74,-645}, {-1701,32,-918},
    {-1582,27,-1136}, {-1618,64,-1394}, {-1446,95,-1586}, {-1110,134,-1588},

    // South breakwater. Turn back into the canal above the bridges.
    {-828,111,-1639}, {-582,76,-1588}, {-302,94,-1666}, {-21,52,-1512},
    {12,78,-1136}, {-12,62,-777}, {0,75,-390}
};
} // namespace ww
