set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import os

map_name = os.environ.get('MAP_NAME', 'DM-Horizon')

def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')

class DistortionCoverage(gdb.Breakpoint):
    def __init__(self):
        super().__init__('UVulkanRenderDevice::Present(UViewport*)')
        self.frames = 0
        self.match = 0
        self.starts = []
        self.found = False
    def stop(self):
        self.frames += 1
        actor = gdb.parse_and_eval('Viewport->Actor')
        game = actor['Level']['Game']
        if not self.match and int(game) and int(game['GameReplicationInfo']) and int(game['GameReplicationInfo']['bMatchHasBegun']):
            self.match = self.frames
            objects = gdb.parse_and_eval('UObject::GObjObjects')
            object_data = objects['Data'].cast(gdb.lookup_type('UObject').pointer().pointer())
            for index in range(int(objects['ArrayNum'])):
                obj = object_data[index]
                if int(obj) and object_name(obj['Class']) == 'PlayerStart':
                    start = obj.cast(gdb.lookup_type('AActor').pointer())
                    if int(start['XLevel']) != int(actor['XLevel']):
                        continue
                    location = start['Location']
                    self.starts.append(tuple(float(location[axis]) for axis in ('X', 'Y', 'Z')))
            print('COVERAGE STARTS', self.starts, flush=True)
        if not self.match or self.found:
            return False
        relative = self.frames - self.match
        if relative >= 1 and relative % 60 == 1 and (relative // 60) < len(self.starts):
            selected = relative // 60
            for axis, value in zip(('X', 'Y', 'Z'), self.starts[selected]):
                gdb.parse_and_eval('Viewport->Actor->Location.%s = %f' % (axis, value))
                gdb.parse_and_eval('Viewport->Actor->Pawn->Location.%s = %f' % (axis, value))
            yaw = (selected % 4) * 8192
            gdb.parse_and_eval('Viewport->Actor->Rotation.Yaw = %d' % yaw)
            gdb.parse_and_eval('Viewport->Actor->Pawn->Rotation.Yaw = %d' % yaw)
            print('COVERAGE CAMERA', selected, self.starts[selected], yaw, flush=True)
        if relative >= 30 and relative % 60 == 30:
            renderer = gdb.parse_and_eval('this->RenderInterface')
            calls = renderer['Frame']['DrawCalls']['_M_impl']['_M_start']
            count = int(renderer['Frame']['DrawCalls']['_M_impl']['_M_finish'] - calls)
            for index in range(count):
                call = calls[index]
                if int(call['ShaderType']) != 13:
                    continue
                texture = call['Texture']
                name = texture['DebugName'] if int(texture) else ''
                address = int(name['_M_dataplus']['_M_p']) if name else 0
                text = gdb.selected_inferior().read_memory(address, 160).tobytes().split(b'\0')[0].decode('ascii', 'replace') if address else ''
                print('COVERAGE DISTORTION', index, text, 'amount=', float(call['DistortionAmount']), 'mask=', int(call['MaskTexture']), flush=True)
                self.found = True
            if self.found:
                gdb.execute('shell import -window root ../diagnostics/%s-distortion-verified.png' % map_name.lower())
        return False
DistortionCoverage()
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 2 120
commands
silent
shell xdotool click 1
disable 2
continue
end
python
gdb.execute("run '%s?Game=UCGameplay.UCDeathmatch?bAutoNumBots=false?NumBots=0' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=600 -AA=off" % map_name)
end
