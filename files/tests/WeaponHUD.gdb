set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')
def dump_element(element, depth=0):
    name = object_name(element)
    if 'WeaponIcon' in name:
        image = object_name(element['Image']) if int(element['Image']) else 'None'
        print('HUD ICON', name, image, 'draw', [float(element[x]) for x in ('DrawX','DrawY','DrawW','DrawH')], 'scale', [float(element[x]) for x in ('ScaleX','ScaleY','ScaleW','ScaleH')], 'uv', [float(element[x]) for x in ('DrawU','DrawV','DrawUL','DrawVL')])
    children = element['ChildElements']
    for index in range(int(children['ArrayNum'])):
        child = children['Data'].cast(gdb.lookup_type('UCanvasElement').pointer().pointer())[index]
        if int(child):
            dump_element(child, depth + 1)
end
set $presentframe = 0
set $switchframe = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands 1
silent
set $presentframe = $presentframe + 1
if !$switchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
printf "WEAPON HUD MATCH frame=%d\n", $presentframe
shell xdotool key 2
set $switchframe = $presentframe
end
if $switchframe && $presentframe == $switchframe + 60
printf "NATIVE SIZES CanvasElement=%d Element_Root=%d Action=%d SCRIPT Action=%d\n", sizeof(UCanvasElement), sizeof(UElement_Root), sizeof(UElementAction), UElementAction::StaticClass()->PropertiesSize
shell import -window root ../diagnostics/weapon-hud-after.png
python
hud = gdb.parse_and_eval('(AUCHUD*)Viewport->Actor->myHUD')
print('HUD STATE bDrawElements', int(hud['bDrawElements']), 'roots', int(hud['Elements']['ArrayNum']))
for index in range(int(hud['Elements']['ArrayNum'])):
    element = hud['Elements']['Data'].cast(gdb.lookup_type('UElement_Root').pointer().pointer())[index]
    if int(element):
        dump_element(element)
end
end
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 2 120
commands 2
silent
shell xdotool click 1
disable 2
continue
end
catch load UCElements.so
commands 3
silent
sharedlibrary UCElements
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
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=300 -AA=off
