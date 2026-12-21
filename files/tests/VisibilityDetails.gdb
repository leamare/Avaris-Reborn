set pagination off
set debuginfod enabled off
set breakpoint pending on
set $presentframe = 0
set $matchframe = 0
set $terrainlog = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands 1
silent
set $presentframe = $presentframe + 1
if !$matchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $matchframe = $presentframe
printf "MATCH frame=%d camera=%f,%f,%f\n", $matchframe, Viewport->Actor->Location.X, Viewport->Actor->Location.Y, Viewport->Actor->Location.Z
end
if $matchframe && $presentframe == $matchframe + 30
shell import -window root ../diagnostics/visibility-details-before.png
set $terrainlog = 1
end
continue
end
break 'ATerrainInfo::Render(FLevelSceneNode*, FRenderInterface*, FVisibilityInterface*, FDynamicLight**, int, FProjectorRenderInfo**, int)'
commands 2
silent
if $terrainlog
printf "TERRAIN height=%d,%d sectors=%d,%d total=%d blocks=%d view=%f,%f,%f\n", HeightmapX, HeightmapY, SectorsX, SectorsY, Sectors._M_impl._M_finish-Sectors._M_impl._M_start, SectorBlocks._M_impl._M_finish-SectorBlocks._M_impl._M_start, SceneNode->ViewOrigin.X, SceneNode->ViewOrigin.Y, SceneNode->ViewOrigin.Z
set $i = 0
while $i < 4 && Sectors.Data[$i]
printf "SECTOR %d offset=%d,%d quads=%d,%d min=%f,%f,%f max=%f,%f,%f location=%f,%f,%f\n", $i, Sectors.Data[$i]->OffsetX, Sectors.Data[$i]->OffsetY, Sectors.Data[$i]->QuadsX, Sectors.Data[$i]->QuadsY, Sectors.Data[$i]->BoundingBox.Min.X, Sectors.Data[$i]->BoundingBox.Min.Y, Sectors.Data[$i]->BoundingBox.Min.Z, Sectors.Data[$i]->BoundingBox.Max.X, Sectors.Data[$i]->BoundingBox.Max.Y, Sectors.Data[$i]->BoundingBox.Max.Z, Sectors.Data[$i]->Location.X, Sectors.Data[$i]->Location.Y, Sectors.Data[$i]->Location.Z
set $i = $i + 1
end
end
continue
end
break UnTerrain.cpp:3461
commands 3
silent
if $terrainlog
printf "TERRAIN BLOCK offset=%d,%d size=%d,%d current=%d visible=%d\n", SectorBlock->OffsetX, SectorBlock->OffsetY, SectorBlock->SizeX, SectorBlock->SizeY, CurrentSectors._M_impl._M_finish-CurrentSectors._M_impl._M_start, VisibleSectorsCount
end
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 4 120
commands 4
silent
shell xdotool click 1
disable 4
continue
end
catch load VulkanDrv.so
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=220 -AA=off
sharedlibrary VulkanDrv
disable 5
continue
