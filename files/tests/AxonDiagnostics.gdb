set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import math
import struct
import time


def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')

class AxonDiagnostics(gdb.Breakpoint):
    def __init__(self):
        super().__init__('UVulkanRenderDevice::Present(UViewport*)')
        self.frames = 0
        self.match = 0
        self.last_time = None
        self.last_frame = None
        self.starts = []
    def stop(self):
        self.frames += 1
        now = time.perf_counter()
        if self.last_time is not None and self.frames % 30 == 0:
            print('AXON FRAME BATCH', self.frames, 'ms/frame=', (now - self.last_time) * 1000. / (self.frames - self.last_frame))
        if self.frames % 30 == 0:
            self.last_time = now
            self.last_frame = self.frames
        actor = gdb.parse_and_eval('Viewport->Actor')
        game = actor['Level']['Game']
        if not self.match and int(game) and int(game['GameReplicationInfo']) and int(game['GameReplicationInfo']['bMatchHasBegun']):
            self.match = self.frames
            print('AXON MATCH frame=', self.match)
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
            print('AXON PLAYER STARTS', self.starts)
        if not self.match:
            return False
        relative = self.frames - self.match
        if relative in (30, 90, 150, 210, 270):
            renderer = gdb.parse_and_eval('this->RenderInterface')
            frame = renderer['Frame']
            vstart = int(frame['Vertices']['_M_impl']['_M_start'])
            vend = int(frame['Vertices']['_M_impl']['_M_finish'])
            stride = int(gdb.parse_and_eval('sizeof(FVulkanVertex)'))
            vertices = gdb.selected_inferior().read_memory(vstart, vend - vstart).tobytes() if vend > vstart else b''
            vcount = len(vertices) // stride
            nonfinite = 0
            for vertex in range(vcount):
                values = struct.unpack_from('<4f', vertices, vertex * stride)
                if not all(math.isfinite(value) for value in values):
                    nonfinite += 1
            istart = int(frame['Indices']['_M_impl']['_M_start'])
            iend = int(frame['Indices']['_M_impl']['_M_finish'])
            indices = gdb.selected_inferior().read_memory(istart, iend - istart).tobytes() if iend > istart else b''
            icount = len(indices) // 4
            invalid = sum(1 for index in struct.unpack('<%dI' % icount, indices) if index >= vcount) if icount else 0
            calls = int(frame['DrawCalls']['_M_impl']['_M_finish'] - frame['DrawCalls']['_M_impl']['_M_start'])
            print('AXON VIEW', relative, 'rotation=', int(actor['Rotation']['Yaw']), int(actor['Rotation']['Pitch']),
                'vertices=', vcount, 'indices=', icount, 'calls=', calls, 'nonfinite=', nonfinite, 'invalidIndices=', invalid)
            gdb.execute('shell import -window root ../diagnostics/axon-before-%d.png' % relative)
        movements = {60: 8192, 120: 16384, 180: 24576, 240: 32768}
        if relative in movements:
            for expression in ('Viewport->Actor->Rotation.Yaw', 'Viewport->Actor->Pawn->Rotation.Yaw'):
                gdb.parse_and_eval('%s = %d' % (expression, movements[relative]))
            for expression in ('Viewport->Actor->Rotation.Pitch', 'Viewport->Actor->Pawn->Rotation.Pitch'):
                gdb.parse_and_eval(expression + ' = 0')
            if self.starts:
                location = self.starts[(relative // 60 - 1) % len(self.starts)]
                for axis, value in zip(('X', 'Y', 'Z'), location):
                    gdb.parse_and_eval('Viewport->Actor->Location.%s = %f' % (axis, value))
                    gdb.parse_and_eval('Viewport->Actor->Pawn->Location.%s = %f' % (axis, value))
                print('AXON MOVE', relative, location)
        return False
AxonDiagnostics()
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 2 120
commands
silent
shell xdotool click 1
disable 2
continue
end
run 'DM-AxonCompressor?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=600 -AA=off
