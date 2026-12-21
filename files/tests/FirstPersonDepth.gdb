set pagination off
set debuginfod enabled off
set breakpoint pending on
set $presentframe = 0
set $matchframe = 0
set $clearlogs = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands 1
silent
set $presentframe = $presentframe + 1
if !$matchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $matchframe = $presentframe
printf "FIRST PERSON MATCH frame=%d behind=%d\n", $matchframe, Viewport->Actor->bBehindView
shell xdotool key Tab
shell xdotool type 'behindview 0'
shell xdotool key Return
end
if $matchframe && $presentframe == $matchframe + 60
shell import -window root ../diagnostics/first-person-depth-after.png
end
continue
end
break 'FVulkanRenderInterface::Clear(int, FColor, int, float, int, unsigned int)'
commands 2
silent
if $clearlogs < 8 && UseDepth
printf "DEPTH CLEAR viewport=%d,%d %dx%d depth=%f stencil=%d\n", State.ViewportX, State.ViewportY, State.ViewportWidth, State.ViewportHeight, Depth, Stencil
set $clearlogs = $clearlogs + 1
end
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 3 120
commands 3
silent
shell xdotool click 1
disable 3
continue
end
catch load VulkanDrv.so
commands 4
silent
sharedlibrary VulkanDrv
disable 4
continue
end
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1?ThirdPerson=False' -INI=Default.ini -USERINI=FirstPerson.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=300 -AA=off
