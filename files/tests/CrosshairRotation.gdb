set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb

frame = 0
matchframe = 0
rotators = []

def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')

def find_object_property(obj, name):
    field = obj['Class']['Children']
    while int(field):
        if object_name(field) == name:
            prop = field.cast(gdb.lookup_type('UProperty').pointer())
            return gdb.parse_and_eval('*(UTexRotator**)%d' % (int(obj) + int(prop['Offset'])))
        field = field['Next']
    return None

class CrosshairTrace(gdb.Breakpoint):
    def stop(self):
        global frame, matchframe, rotators
        frame += 1
        actor = gdb.parse_and_eval('Viewport->Actor')
        game = actor['Level']['Game']
        if not matchframe and int(game) and int(game['GameReplicationInfo']) and int(game['GameReplicationInfo']['bMatchHasBegun']):
            matchframe = frame
        if not matchframe:
            return False
        relative = frame - matchframe
        if relative == 30:
            pawn = gdb.parse_and_eval('(AUCPawn*)Viewport->Actor->Pawn')
            energy = pawn['EnergyWeapon']
            print('CROSSHAIR WEAPON', object_name(energy) if int(energy) else '-')
            if int(energy):
                gdb.parse_and_eval('Viewport->Actor->Pawn->Weapon = (AWeapon*)%d' % int(energy))
                gdb.parse_and_eval('Viewport->Actor->Pawn->PendingWeapon = (AWeapon*)0')
                for name in ('CrosshairRotatorLR', 'CrosshairRotatorTB', 'CrosshairRotatorNub'):
                    rotator = find_object_property(energy, name)
                    if rotator is not None and int(rotator):
                        rotators.append(rotator)
                        print('ROTATOR', name, object_name(rotator), 'offset=', float(rotator['UOffset']), float(rotator['VOffset']))
        captures = {60: (0, 'yaw0'), 90: (8192, 'yaw45'), 120: (16384, 'yaw90'), 150: (32768, 'yaw180')}
        if relative in captures:
            yaw, label = captures[relative]
            for rotator in rotators:
                gdb.parse_and_eval('((UTexRotator*)%d)->Rotation.Yaw = %d' % (int(rotator), yaw))
            print('CROSSHAIR ANGLE', label, 'rotators=', len(rotators))
            gdb.execute('shell import -window root ../diagnostics/crosshair-%s-before.png' % label)
        return False
CrosshairTrace('UVulkanRenderDevice::Present(UViewport*)')

class InitialClick(gdb.Breakpoint):
    def __init__(self):
        super().__init__('UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)')
        self.count = 0
    def stop(self):
        self.count += 1
        if self.count == 120:
            gdb.execute('shell xdotool click 1')
            self.enabled = False
        return False
InitialClick()
end
run 'CTF-Aqueduct?EnergyWeapon=UCInventory.UCWeap_Stinger?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=400 -AA=off
