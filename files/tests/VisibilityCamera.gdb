set pagination off
set debuginfod enabled off
set breakpoint pending on
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 1 120
commands 1
silent
shell xdotool click 1
disable 1
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 2 120
commands 2
silent
printf "BEFORE viewport=%d,%d scale=%f,%f offset=%d,%d FOV=%f scaleFOV=%f,%f\n", Viewport->SizeX, Viewport->SizeY, Viewport->ScaleX, Viewport->ScaleY, Viewport->OffsetX, Viewport->OffsetY, Viewport->Actor->FovAngle, Viewport->ScaleFOVX, Viewport->ScaleFOVY
printf "BEFORE rotation yaw=%d pitch=%d\n", Viewport->Actor->Rotation.Yaw, Viewport->Actor->Rotation.Pitch
shell xdotool mousemove_relative -- 500 0
disable 2
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 3 40
commands 3
silent
printf "AFTER YAW viewport=%d,%d scale=%f,%f offset=%d,%d rotation=%d,%d\n", Viewport->SizeX, Viewport->SizeY, Viewport->ScaleX, Viewport->ScaleY, Viewport->OffsetX, Viewport->OffsetY, Viewport->Actor->Rotation.Yaw, Viewport->Actor->Rotation.Pitch
shell xdotool mousemove_relative -- 0 80
disable 3
continue
end
python
import gdb
import time
last_batch = None
def frame_batch(frame):
    global last_batch
    now = time.perf_counter()
    if last_batch is not None:
        print('FRAME BATCH', frame, 'ms/frame', round((now - last_batch) * 1000.0 / 50.0, 3))
    last_batch = now
end
set $presentframe = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands 4
silent
set $presentframe = $presentframe + 1
if $presentframe % 50 == 0
python frame_batch(int(gdb.parse_and_eval('$presentframe')))
end
if $presentframe == 300
shell import -window root ../diagnostics/visibility-before.png
end
if $presentframe == 360
printf "AFTER PITCH rotation yaw=%d pitch=%d\n", Viewport->Actor->Rotation.Yaw, Viewport->Actor->Rotation.Pitch
printf "FRAME RESOURCES vertices=%llu indices=%llu calls=%llu textures=%llu\n", this->RenderInterface.Frame.Vertices._M_impl._M_finish - this->RenderInterface.Frame.Vertices._M_impl._M_start, this->RenderInterface.Frame.Indices._M_impl._M_finish - this->RenderInterface.Frame.Indices._M_impl._M_start, this->RenderInterface.Frame.DrawCalls._M_impl._M_finish - this->RenderInterface.Frame.DrawCalls._M_impl._M_start, this->GetContext()->Textures._M_impl._M_finish - this->GetContext()->Textures._M_impl._M_start
set $callindex = 0
set $worldwrites = 0
set $skyreads = 0
set $skymaskwrites = 0
while $callindex < this->RenderInterface.Frame.DrawCalls._M_impl._M_finish - this->RenderInterface.Frame.DrawCalls._M_impl._M_start
set $call = this->RenderInterface.Frame.DrawCalls._M_impl._M_start[$callindex]
if $call.StencilTest && $call.StencilReference == 1 && $call.StencilPass == 2
set $worldwrites = $worldwrites + 1
end
if $call.StencilTest && $call.StencilReference == 0 && $call.StencilCompare == 2
set $skyreads = $skyreads + 1
end
if $call.StencilTest && $call.StencilReference == 0 && $call.StencilPass == 2
set $skymaskwrites = $skymaskwrites + 1
end
set $callindex = $callindex + 1
end
printf "FRAME STENCIL worldWrites=%d skyEqualZero=%d replaceZero=%d\n", $worldwrites, $skyreads, $skymaskwrites
printf "RESOURCE CALLS pipelines=%d buffers=%d show=%d sync=%d resize=%d windowFrames=%d\n", $pipelinecalls, $buffercalls, $showcalls, $synccalls, $resizecalls, $framecalls
shell import -window root ../diagnostics/visibility-after.png
end
continue
end
set $pipelinecalls = 0
set $buffercalls = 0
set $showcalls = 0
set $synccalls = 0
set $resizecalls = 0
set $framecalls = 0
break 'vkCreateGraphicsPipelines'
commands 5
silent
set $pipelinecalls = $pipelinecalls + 1
continue
end
break 'vkCreateBuffer'
commands 6
silent
set $buffercalls = $buffercalls + 1
continue
end
break 'SDL_ShowWindow'
commands 7
silent
set $showcalls = $showcalls + 1
continue
end
break 'SDL_SyncWindow'
commands 8
silent
set $synccalls = $synccalls + 1
continue
end
break 'FVulkanContext::Resize(int, int)'
commands 9
silent
set $resizecalls = $resizecalls + 1
continue
end
break 'USDLViewport::UpdateWindowFrame()'
commands 10
silent
set $framecalls = $framecalls + 1
continue
end
set $querysamples = 0
break UnRenderVisibility.cpp:498
commands 11
silent
if $querysamples < 24
set $querysamples = $querysamples + 1
next
printf "QUERY index=%u pixels=%llu completed=%d\n", QueryIndex, dwPixels, bCompleted
end
continue
end
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=false?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=400 -AA=off -CAPTUREFRAME=360 -CAPTURE=../diagnostics/visibility-after-vulkan.bmp
