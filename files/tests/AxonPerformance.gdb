set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import os
import time
selected_yaw = int(os.environ.get('AXON_YAW', '8192'))

def inferior_cpu():
    stat = open('/proc/%d/stat' % gdb.selected_inferior().pid).read().split()
    hz = os.sysconf(os.sysconf_names['SC_CLK_TCK'])
    return int(stat[13]) / hz, int(stat[14]) / hz
perf_start = None
cpu_start = None
end
set $presentframe = 0
set $matchframe = 0
set $reusevertexstart = 0
set $reuseindexstart = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands
silent
set $presentframe = $presentframe + 1
if !$matchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $matchframe = $presentframe
end
if $matchframe && $presentframe == $matchframe + 55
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
if $matchframe && $presentframe == $matchframe + 59
python
gdb.execute('shell import -window root ../diagnostics/axon-performance-%d.png' % selected_yaw)
end
end
if $matchframe && $presentframe == $matchframe + 60
set $reusevertexstart = this->RenderInterface.ReusedStreamCopies
set $reuseindexstart = this->RenderInterface.ReusedIndexCopies
python
perf_start = time.perf_counter()
cpu_start = inferior_cpu()
print('AXON POSTWARMUP START', selected_yaw)
end
end
if $matchframe && $presentframe == $matchframe + 560
python
cpu_end = inferior_cpu()
print('AXON POSTWARMUP RESULT yaw=%d frames=500 elapsed=%.6f user=%.6f sys=%.6f' % (selected_yaw, time.perf_counter() - perf_start, cpu_end[0] - cpu_start[0], cpu_end[1] - cpu_start[1]))
print('AXON COPY REUSE vertex=%d index=%d' % (int(gdb.parse_and_eval('this->RenderInterface.ReusedStreamCopies')) - int(gdb.parse_and_eval('$reusevertexstart')), int(gdb.parse_and_eval('this->RenderInterface.ReusedIndexCopies')) - int(gdb.parse_and_eval('$reuseindexstart'))))
end
shell xdotool key Tab
shell xdotool type 'quit'
shell xdotool key Return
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
run 'DM-AxonCompressor?Game=UCGameplay.UCDeathmatch?bAutoNumBots=false?NumBots=0' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=1000 -AA=off
