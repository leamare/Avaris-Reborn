set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import os
selected_yaw = int(os.environ.get('AXON_YAW', '8192'))
end
set $presentframe = 0
set $matchframe = 0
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
python
for expression in ('Viewport->Actor->Rotation.Yaw', 'Viewport->Actor->Pawn->Rotation.Yaw'):
    gdb.parse_and_eval('%s = %d' % (expression, selected_yaw))
for expression in ('Viewport->Actor->Rotation.Pitch', 'Viewport->Actor->Pawn->Rotation.Pitch'):
    gdb.parse_and_eval(expression + ' = 0')
print('AXON PERFORMANCE YAW', selected_yaw)
end
end
if $matchframe && $presentframe == $matchframe + 15
python
gdb.execute('shell import -window root ../diagnostics/axon-performance-%d.png' % selected_yaw)
end
end
if $matchframe && $presentframe == $matchframe + 30
disable 1
end
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 2 120
commands
silent
shell xdotool click 1
disable 2
continue
end
run 'DM-AxonCompressor?Game=UCGameplay.UCDeathmatch?bAutoNumBots=false?NumBots=0' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=500 -AA=off
