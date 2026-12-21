set pagination off
set debuginfod enabled off
set breakpoint pending on
set $presentframe = 0
set $matchframe = 0
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
commands
silent
shell xdotool click 1
disable 1
continue
end
ignore 1 120
break 'UVulkanRenderDevice::Present(UViewport*)'
commands
silent
set $presentframe = $presentframe + 1
if !$matchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $matchframe = $presentframe
end
if $matchframe && $presentframe == $matchframe + 60
set $renderer = this
set $calls = $renderer->RenderInterface.Frame.DrawCalls._M_impl._M_start
set $count = $renderer->RenderInterface.Frame.DrawCalls._M_impl._M_finish - $calls
set $index = 0
set $projectors = 0
set $alphablend = 0
while $index < $count
if $calls[$index].Texture2 && !$calls[$index].DepthWrite
set $projectors = $projectors + 1
end
if $calls[$index].CombineOperation == 5
set $alphablend = $alphablend + 1
end
set $index = $index + 1
end
printf "PROJECTOR base/depth-clear candidates=%d alpha-compose=%d calls=%d targets=%d\n", $projectors, $alphablend, $count, $renderer->RenderInterface.RenderTargets._M_t._M_impl._M_node_count
shell import -window root ../diagnostics/projector-after.png
end
continue
end
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=300 -AA=off
