set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb

def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')

def call_fire(value):
    import struct
    controller = gdb.parse_and_eval('Viewport->Actor')
    gdb.parse_and_eval('Viewport->Actor->bFire = %d' % (1 if value != 0.0 else 0))
    name = int(gdb.parse_and_eval('(FName*)malloc(4)'))
    gdb.parse_and_eval('((FName*)%d)->Construct("Fire", 1)' % name)
    function = gdb.parse_and_eval('((UObject*)%d)->FindFunction(*(FName*)%d, 0)' % (int(controller), name))
    params = int(gdb.parse_and_eval('(void*)malloc(4)'))
    gdb.selected_inferior().write_memory(params, struct.pack('<f', value))
    print('FIRE DIRECT', value, 'function=', int(function))
    gdb.parse_and_eval('((UObject*)%d)->ProcessEvent((UFunction*)%d, (void*)%d, (void*)0)' % (int(controller), int(function), params))
    gdb.parse_and_eval('(void)free((void*)%d)' % params)
    gdb.parse_and_eval('(void)free((void*)%d)' % name)

class CrosshairPlacement(gdb.Breakpoint):
    def __init__(self):
        super().__init__('UnCanvas.cpp:46')
        self.count = 0
        self.displaced = 0
        self.bounds = {}
    def stop(self):
        match = int(gdb.parse_and_eval('$matchframe'))
        frame = int(gdb.parse_and_eval('$presentframe'))
        if not match or frame < match + 90 or frame > match + 240:
            return False
        material = gdb.parse_and_eval('Material')
        if not int(material):
            return False
        name = object_name(material)
        if not name.startswith('CH_'):
            return False
        self.count += 1
        x, y = float(gdb.parse_and_eval('X')), float(gdb.parse_and_eval('Y'))
        width, height = float(gdb.parse_and_eval('XL')), float(gdb.parse_and_eval('YL'))
        canvas = gdb.parse_and_eval('this')
        clipx, clipy = float(canvas['ClipX']), float(canvas['ClipY'])
        centerx, centery = x + width * .5, y + height * .5
        bounds = self.bounds.setdefault(name, [centerx, centerx, centery, centery])
        bounds[0], bounds[1] = min(bounds[0], centerx), max(bounds[1], centerx)
        bounds[2], bounds[3] = min(bounds[2], centery), max(bounds[3], centery)
        if abs(centerx - clipx * .5) > 150 or abs(centery - clipy * .5) > 150:
            self.displaced += 1
            print('CROSSHAIR DISPLACED', frame - match, name, 'center=', centerx, centery, 'canvas=', clipx, clipy)
        if (frame - match) in (91, 120, 150, 180, 239):
            print('CROSSHAIR FRAME', frame - match, name, 'center=', centerx, centery, 'size=', width, height, 'dist=', float(gdb.parse_and_eval('Viewport->Actor->CrosshairDist')))
        if frame == match + 239:
            print('CROSSHAIR SUMMARY draws=', self.count, 'displaced=', self.displaced, 'bounds=', self.bounds)
        return False
CrosshairPlacement()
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
if $matchframe && $presentframe == $matchframe + 30
python
controller = gdb.parse_and_eval('Viewport->Actor')
pawn = gdb.parse_and_eval('Viewport->Actor->Pawn')
energy = gdb.parse_and_eval('((AUCPawn*)Viewport->Actor->Pawn)->EnergyWeapon')
ammo_name = int(gdb.parse_and_eval('(FName*)malloc(4)'))
gdb.parse_and_eval('((FName*)%d)->Construct("SetEnergyAmmo", 1)' % ammo_name)
ammo_function = gdb.parse_and_eval('((UObject*)%d)->FindFunction(*(FName*)%d, 0)' % (int(pawn), ammo_name))
import struct
ammo_params = int(gdb.parse_and_eval('(void*)calloc(1, 8)'))
gdb.selected_inferior().write_memory(ammo_params, struct.pack('<fI', 100.0, 0))
gdb.parse_and_eval('((UObject*)%d)->ProcessEvent((UFunction*)%d, (void*)%d, (void*)0)' % (int(pawn), int(ammo_function), ammo_params))
gdb.parse_and_eval('(void)free((void*)%d)' % ammo_params)
gdb.parse_and_eval('(void)free((void*)%d)' % ammo_name)
name = int(gdb.parse_and_eval('(FName*)malloc(4)'))
gdb.parse_and_eval('((FName*)%d)->Construct("SwitchToWeapon", 1)' % name)
function = gdb.parse_and_eval('((UObject*)%d)->FindFunction(*(FName*)%d, 0)' % (int(controller), name))
params = int(gdb.parse_and_eval('(void*)calloc(1, 16)'))
gdb.selected_inferior().write_memory(params, int(pawn).to_bytes(8, 'little') + int(energy).to_bytes(8, 'little'))
print('SWITCH DIRECT', object_name(energy), 'function=', int(function))
gdb.parse_and_eval('((UObject*)%d)->ProcessEvent((UFunction*)%d, (void*)%d, (void*)0)' % (int(controller), int(function), params))
gdb.parse_and_eval('(void)free((void*)%d)' % params)
gdb.parse_and_eval('(void)free((void*)%d)' % name)
end
end
if $matchframe && $presentframe == $matchframe + 90
python
print('CROSSHAIR WEAPON', object_name(gdb.parse_and_eval('Viewport->Actor->Pawn->Weapon')))
call_fire(1.0)
end
end
if $matchframe && $presentframe == $matchframe + 240
python
call_fire(0.0)
end
end
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 3 120
commands
silent
shell xdotool click 1
disable 3
continue
end
run 'CTF-Aqueduct?EnergyWeapon=UCInventory.UCWeap_Stinger?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=500 -AA=off
