set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb

def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')

def name_index(index):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[index]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')

class AudioTrace(gdb.Breakpoint):
    def stop(self):
        cue = int(gdb.parse_and_eval('SoundCue.Index'))
        ambient = int(gdb.parse_and_eval('bAmbient'))
        name = name_index(cue)
        if ambient or 'ST_' in name:
            print('AUDIO CALL', name, 'ambient=', ambient, 'actor=', object_name(gdb.parse_and_eval('SrcActor')) if int(gdb.parse_and_eval('SrcActor')) else '-')
        return False
AudioTrace('UALAudioSubsystem::PlaySoundCue(AActor*, FName, int, float)')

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
weapon = gdb.parse_and_eval('Viewport->Actor->Pawn->Weapon')
pawn = gdb.parse_and_eval('(AUCPawn*)Viewport->Actor->Pawn')
energy = pawn['EnergyWeapon']
print('ENERGY INVENTORY', object_name(energy) if int(energy) else '-')
print('STINGER SELECTED', object_name(weapon) if int(weapon) else '-')
end
python
call_fire(1.0)
end
end
if $matchframe && $presentframe == $matchframe + 150
python
controller = gdb.parse_and_eval('(AUCPlayerController*)Viewport->Actor')
weapon = gdb.parse_and_eval('Viewport->Actor->Pawn->Weapon')
print('FIRE STATE bFire=', int(controller['bFire']), 'hijack=', int(controller['MasterHijackKey']), 'combo=', int(controller['bCombo']), int(controller['ComboLevel']), 'viewMatches=', int(controller['Pawn']) == int(controller['ViewTarget']))
state_frame = weapon['StateFrame']
if int(state_frame):
    print('WEAPON STATE', object_name(state_frame['StateNode']))
audio = gdb.parse_and_eval('(UALAudioSubsystem*)UEngine::GEngine->Audio')
start = int(audio['Effects']['_M_impl']['_M_start'])
finish = int(audio['Effects']['_M_impl']['_M_finish'])
count = int((finish - start) / int(gdb.parse_and_eval('sizeof(UALAudioSubsystem::FEffect)')))
for index in range(count):
    effect = gdb.Value(start).cast(gdb.lookup_type('UALAudioSubsystem::FEffect').pointer()) + index
    if 'ST_FireLoop' in name_index(int(effect['Cue']['Index'])):
        print('STINGER AUTHORED GAIN gain=', float(effect['Gain']), 'authored=', float(effect['Distance']['AuthoredGain']), 'expected=', .8 * .5649369748123025)
end
shell import -window root ../diagnostics/stinger-fire-before.png
end
if $matchframe && $presentframe == $matchframe + 240
python
call_fire(0.0)
end
end
if $matchframe && $presentframe == $matchframe + 330
python
audio = gdb.parse_and_eval('(UALAudioSubsystem*)UEngine::GEngine->Audio')
start = int(audio['Effects']['_M_impl']['_M_start'])
finish = int(audio['Effects']['_M_impl']['_M_finish'])
count = int((finish - start) / int(gdb.parse_and_eval('sizeof(UALAudioSubsystem::FEffect)')))
print('AUDIO AFTER RELEASE count=', count)
for index in range(count):
    effect = gdb.Value(start).cast(gdb.lookup_type('UALAudioSubsystem::FEffect').pointer()) + index
    print('ACTIVE EFFECT', name_index(int(effect['Cue']['Index'])), 'source=', int(effect['Source']), 'gain=', float(effect['Gain']), 'actor=', object_name(effect['Actor']) if int(effect['Actor']) else '-')
end
shell import -window root ../diagnostics/stinger-release-before.png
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
run 'CTF-Aqueduct?EnergyWeapon=UCInventory.UCWeap_Stinger?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=600 -AA=off
