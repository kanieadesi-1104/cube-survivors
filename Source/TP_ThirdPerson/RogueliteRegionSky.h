#pragma once
#include "CoreTypes.h"

class UWorld;
class AActor;

// A floor owns its distant scenery and removes it with the rest of the generated geometry.
AActor* SpawnRogueliteRegionSky(UWorld& World, int32 FloorNumber);
