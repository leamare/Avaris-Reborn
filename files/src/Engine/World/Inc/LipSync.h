// Mouths that move with a voice, for the script functions PlayLIPSincAnim and the like.

#pragma once

#include "Engine.h"

void LipSyncTick( ULevel* Level, FLOAT DeltaSeconds );
void LipSyncForget( AActor* Actor );
