set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
current_actor = ''
def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')
end
set $presentframe = 0
set $matchframe = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands 1
silent
set $presentframe = $presentframe + 1
if !$matchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $matchframe = $presentframe
printf "INPUT MATCH frame=%d yaw=%d pitch=%d\n", $matchframe, Viewport->Actor->Rotation.Yaw, Viewport->Actor->Rotation.Pitch
end
if $matchframe && $presentframe == $matchframe + 30
shell xdotool key o
end
if $matchframe && $presentframe == $matchframe + 60
shell import -window root ../diagnostics/debug-text-before.png
shell xdotool key grave
end
if $matchframe && $presentframe == $matchframe + 90
printf "INPUT AFTER GRAVE yaw=%d pitch=%d\n", Viewport->Actor->Rotation.Yaw, Viewport->Actor->Rotation.Pitch
shell xdotool key grave
end
if $matchframe && $presentframe == $matchframe + 120
printf "INPUT SECOND GRAVE yaw=%d pitch=%d\n", Viewport->Actor->Rotation.Yaw, Viewport->Actor->Rotation.Pitch
shell xdotool mousemove_relative -- 150 40
end
if $matchframe && $presentframe == $matchframe + 150
printf "INPUT RELATIVE yaw=%d pitch=%d\n", Viewport->Actor->Rotation.Yaw, Viewport->Actor->Rotation.Pitch
shell import -window root ../diagnostics/input-render-before.png
end
continue
end
break 'USkeletalMeshInstance::Render(FDynamicActor*, FLevelSceneNode*, TList<FDynamicLight*>*, TList<FProjectorRenderInfo*>*, FRenderInterface*)'
commands 2
silent
python
current_actor = object_name(gdb.parse_and_eval('Owner->Actor'))
end
continue
end
set $depthlogs = 0
break 'FVulkanRenderInterface::DrawPrimitive(EPrimitiveType, int, int, int, int)'
commands 3
silent
python
if 'Weap' in current_actor and int(gdb.parse_and_eval('$depthlogs')) < 20:
    print('WEAPON DEPTH', current_actor, 'test', int(gdb.parse_and_eval('Material.ZTest')), 'write', int(gdb.parse_and_eval('Material.ZWrite')), 'type', int(gdb.parse_and_eval('Material.ShaderType')))
    gdb.parse_and_eval('$depthlogs = $depthlogs + 1')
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
commands 5
silent
sharedlibrary VulkanDrv
disable 5
continue
end
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=400 -AA=off
