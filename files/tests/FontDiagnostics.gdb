set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')
end
set $presentframe = 0
set $matchframe = 0
set $fontlogs = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands 1
silent
set $presentframe = $presentframe + 1
if !$matchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $matchframe = $presentframe
shell xdotool key Tab
shell xdotool type 'set UCHUD bDebugNumbers true'
shell xdotool key Return
end
if $matchframe && $presentframe == $matchframe + 60
printf "DEBUG NUMBERS=%d\n", ((AUCHUD*)Viewport->Actor->myHUD)->bDebugNumbers
shell xdotool keyup o
shell import -window root ../diagnostics/debug-text-after.png
end
continue
end
break 'UCanvas::DrawTile(UMaterial*, float, float, float, float, float, float, float, float, float, FPlane, int, int, FMatrix*)'
commands 2
silent
if $matchframe && $fontlogs < 160
printf "FONT TILE %s xywh=%f,%f,%f,%f uv=%f,%f,%f,%f alpha=%f style=%d\n", ((FNameEntry**)FName::Names.Data)[Material->Name.Index]->Name, X, Y, XL, YL, U, V, UL, VL, DrawColor.W, this->Style
set $fontlogs = $fontlogs + 1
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
break VulkanRenderInterface.cpp:589
commands 4
silent
if Texture->GetTextureInterface()->GetUTexture()
printf "FONT FORMAT %s format=%d size=%d,%d\n", ((FNameEntry**)FName::Names.Data)[Texture->GetTextureInterface()->GetUTexture()->Name.Index]->Name, SourceFormat, Width, Height
else
printf "FONT FORMAT native format=%d size=%d,%d\n", SourceFormat, Width, Height
end
continue
end
catch load VulkanDrv.so
commands 5
silent
sharedlibrary VulkanDrv
disable 5
continue
end
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=300 -AA=off
