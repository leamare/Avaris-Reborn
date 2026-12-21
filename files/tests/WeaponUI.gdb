set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
current_mesh_name = ''
def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')
end
set $presentframe = 0
set $switchsent = 0
set $switchframe = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands 1
silent
set $presentframe = $presentframe + 1
if !$switchsent && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
printf "MATCH READY frame=%d viewport=%d,%d\n", $presentframe, Viewport->SizeX, Viewport->SizeY
shell xdotool key 2
set $switchsent = 1
set $switchframe = $presentframe
end
if $switchsent && $presentframe == $switchframe + 30
printf "WEAPON viewport=%d,%d scale=%f,%f FOV=%f match=%d\n", Viewport->SizeX, Viewport->SizeY, Viewport->ScaleFOVX, Viewport->ScaleFOVY, Viewport->Actor->FovAngle, Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
python
if int(gdb.parse_and_eval('Viewport->Actor->Pawn')) and int(gdb.parse_and_eval('Viewport->Actor->Pawn->Weapon')):
    print('SELECTED WEAPON', object_name(gdb.parse_and_eval('Viewport->Actor->Pawn->Weapon')))
end
shell import -window root ../diagnostics/weapon-ui-after.png
end
continue
end
break 'UVulkanRenderDevice::Init'
commands 2
silent
printf "SKIN global=%d\n", GHardwareSkinning
continue
end
set $meshcount = 0
break UnSkeletalMesh.cpp:163
commands 3
silent
if $meshcount < 12 && bStreamCallback
printf "SKIN STREAM callback=%d p0=%f,%f,%f p1=%f,%f,%f p2=%f,%f,%f\n", bStreamCallback, ((FAnimMeshVertex*)Dest)[0].Position.X, ((FAnimMeshVertex*)Dest)[0].Position.Y, ((FAnimMeshVertex*)Dest)[0].Position.Z, ((FAnimMeshVertex*)Dest)[1].Position.X, ((FAnimMeshVertex*)Dest)[1].Position.Y, ((FAnimMeshVertex*)Dest)[1].Position.Z, ((FAnimMeshVertex*)Dest)[2].Position.X, ((FAnimMeshVertex*)Dest)[2].Position.Y, ((FAnimMeshVertex*)Dest)[2].Position.Z
set $meshcount = $meshcount + 1
end
continue
end
break 'USkeletalMeshInstance::Render(FDynamicActor*, FLevelSceneNode*, TList<FDynamicLight*>*, TList<FProjectorRenderInfo*>*, FRenderInterface*)'
commands 4
silent
python
current_mesh_name = object_name(gdb.parse_and_eval('Owner->Actor'))
if int(gdb.parse_and_eval('$switchsent')):
    print('SKELETAL OWNER', current_mesh_name)
end
continue
end
break 'UVertMeshInstance::Render(FDynamicActor*, FLevelSceneNode*, TList<FDynamicLight*>*, TList<FProjectorRenderInfo*>*, FRenderInterface*)'
commands 5
silent
python
current_mesh_name = object_name(gdb.parse_and_eval('Owner->Actor'))
if int(gdb.parse_and_eval('$switchsent')):
    print('VERTMESH OWNER', current_mesh_name)
end
continue
end
set $drawmatrix = 0
break 'FVulkanRenderInterface::DrawPrimitive(EPrimitiveType, int, int, int, int)'
commands 6
silent
python
if 'Weap' in current_mesh_name and int(gdb.parse_and_eval('$switchsent')) and int(gdb.parse_and_eval('$drawmatrix')) < 24:
    local = gdb.parse_and_eval('State.Local')
    projection = gdb.parse_and_eval('State.Projection')
    print('WEAPON LOCAL', current_mesh_name, 'scale', float(local['M'][0][0]), float(local['M'][1][1]), float(local['M'][2][2]), 'proj', float(projection['M'][0][0]), float(projection['M'][1][1]), float(projection['M'][2][3]))
    gdb.parse_and_eval('$drawmatrix = $drawmatrix + 1')
end
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 7 120
commands 7
silent
shell xdotool click 1
disable 7
continue
end
catch load VulkanDrv.so
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=500 -AA=off
sharedlibrary VulkanDrv
disable 8
continue
