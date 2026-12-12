#pragma once
#include "CityWorld.h"

namespace ww {
inline const std::vector<XMFLOAT3> CanalCircuit{
    {0,75,-260},{0,64,-90},{0,82,95},{25,105,220},{140,116,285},
    {320,95,285},{475,72,250},{540,58,125},{540,48,-60},{540,62,-225},
    {505,84,-400},{405,102,-510},{240,87,-540},{80,68,-525},{0,75,-390}
};
WorldMesh BuildGate();
WorldMesh BuildTraffic();
}
