set pagination off
set debuginfod enabled off
set breakpoint pending on
set $presentframe = 0
set $matchframe = 0
set $profilestarted = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands
silent
set $presentframe = $presentframe + 1
if !$matchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $matchframe = $presentframe
end
if $matchframe && $presentframe == $matchframe + 5
set Viewport->Actor->Location.X = -2167
set Viewport->Actor->Location.Y = 1696
set Viewport->Actor->Location.Z = 340
set Viewport->Actor->Pawn->Location.X = -2167
set Viewport->Actor->Pawn->Location.Y = 1696
set Viewport->Actor->Pawn->Location.Z = 340
set Viewport->Actor->Rotation.Yaw = 8192
set Viewport->Actor->Pawn->Rotation.Yaw = 8192
set Viewport->Actor->Rotation.Pitch = 0
set Viewport->Actor->Pawn->Rotation.Pitch = 0
end
if $matchframe && $presentframe == $matchframe + 30
set $profilestarted = 1
printf "CALLGRIND GAMEPLAY START match=%d\n", $matchframe
shell callgrind_control -z
disable 1
end
continue
end
break 'UVulkanRenderDevice::Exit(UViewport*)'
commands
silent
shell callgrind_control -i off
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 3 120
commands
silent
shell xdotool click 1
disable 3
continue
end
run 'DM-AxonCompressor?Game=UCGameplay.UCDeathmatch?bAutoNumBots=false?NumBots=0' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=400 -AA=off
if !$profilestarted
printf "CALLGRIND NO MATCH\n"
end
