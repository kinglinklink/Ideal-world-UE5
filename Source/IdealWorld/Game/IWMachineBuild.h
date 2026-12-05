// Not a reflected header. UHT never parses this, so it can name the core's spawn plan.
#pragma once

#include "IWMachineActor.h"
#include "IWSpawnPlan.h"

void IWBuildMachine(AIWMachineActor& Actor, const IW::SpawnPlan& Plan, int32 BodyIndex);
