set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import os
import time
selected_yaw = int(os.environ.get('AXON_YAW', '8192'))
profile_calls = None
profile_stats = {}

class ProfileReturn(gdb.FinishBreakpoint):
    def __init__(self, name, started):
        super().__init__(gdb.newest_frame(), internal=True)
        self.name = name
        self.started = started
    def stop(self):
        elapsed = time.perf_counter() - self.started
        stats = profile_stats.setdefault(self.name, [0, 0., 0.])
        stats[0] += 1
        stats[1] += elapsed
        stats[2] = max(stats[2], elapsed)
        return False

class ProfileCall(gdb.Breakpoint):
    def __init__(self, name):
        self.profile_name = name
        super().__init__(name)
    def stop(self):
        ProfileReturn(self.profile_name, time.perf_counter())
        return False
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
python
if profile_calls is None:
    profile_calls = [ProfileCall('vkWaitForFences'), ProfileCall('vkQueueSubmit'), ProfileCall('vkQueuePresentKHR'),
        ProfileCall('FVulkanContext::RenderToTexture'), ProfileCall('UShadowBitmapMaterial::Get'), ProfileCall('APlayerController::eventPlayerCalcView')]
end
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
python
for name, stats in profile_stats.items():
    print('AXON VULKAN PROFILE', selected_yaw, name, 'calls=', stats[0], 'seconds=', stats[1], 'averageMs=', stats[1] * 1000. / stats[0], 'maxMs=', stats[2] * 1000.)
end
