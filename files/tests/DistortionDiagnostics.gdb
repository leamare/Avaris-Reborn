set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import os

map_name = os.environ.get('MAP_NAME', 'DM-Praxis')

def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 160).tobytes().split(b'\0')[0].decode('ascii', 'replace')

class DistortionTrace(gdb.Breakpoint):
    def __init__(self):
        super().__init__('UPSDistortionMaterial::PreRender(FRenderInterface*)')
        self.samples = 0
    def stop(self):
        if self.samples >= 4:
            return False
        self.samples += 1
        material = gdb.parse_and_eval('this')
        print('DISTORTION', object_name(material), 'amount=', float(material['DistortionAmount']), flush=True)
        client = gdb.parse_and_eval('UTexture::__Client')
        if int(client):
            if float(client['MaxDistortion']) == 0.0:
                gdb.execute('set UTexture::__Client->MaxDistortion = 35.0')
            print('DISTORTION MAX', float(client['MaxDistortion']), flush=True)
        for member in ('DistortionMaterial', 'Mask'):
            value = material[member]
            if not int(value):
                print('DISTORTION INPUT', member, 'NULL', flush=True)
                continue
            print('DISTORTION INPUT', member, object_name(value), 'class=', object_name(value['Class']), flush=True)
            if object_name(value['Class']) == 'TexEnvMap':
                print('DISTORTION ENVMAP', member, int(value.cast(gdb.lookup_type('UTexEnvMap').pointer())['EnvMapType']), flush=True)
            if object_name(value['Class']) == 'Texture':
                texture = value.cast(gdb.lookup_type('UTexture').pointer())
                print('DISTORTION TEXTURE', member, 'format=', int(texture['Format']), 'size=', int(texture['USize']), int(texture['VSize']), flush=True)
        return False
DistortionTrace()
end
python
class Capture(gdb.Breakpoint):
    def __init__(self):
        super().__init__('UVulkanRenderDevice::Present(UViewport*)')
        self.frames = 0
    def stop(self):
        self.frames += 1
        if self.frames == 240:
            renderer = gdb.parse_and_eval('this->RenderInterface')
            frame = renderer['Frame']
            vertices = frame['Vertices']['_M_impl']['_M_start']
            indices = frame['Indices']['_M_impl']['_M_start']
            calls = frame['DrawCalls']['_M_impl']['_M_start']
            count = int(frame['DrawCalls']['_M_impl']['_M_finish'] - calls)
            vertex_base = 0
            vertex_count = int(frame['Vertices']['_M_impl']['_M_finish'] - frame['Vertices']['_M_impl']['_M_start'])
            for index in range(count):
                call = calls[index]
                if int(call['ShaderType']) == 13:
                    index_offset = int(call['FirstIndex'])
                    first = int(indices[index_offset]) if int(call['IndexCount']) else int(call['FirstVertex'])
                    mask_texture = call['MaskTexture']
                    mask_name_value = mask_texture['DebugName'] if int(mask_texture) else ''
                    mask_address = int(mask_name_value['_M_dataplus']['_M_p']) if mask_name_value else 0
                    mask_name = gdb.selected_inferior().read_memory(mask_address, 160).tobytes().split(b'\0')[0].decode('ascii', 'replace') if mask_address else ''
                    print('DISTORTION INDEX', index, 'base=', vertex_base, 'count=', int(call['VertexCount']), 'first=', first, 'total=', vertex_count, 'mask=', mask_name, flush=True)
                    if 'Tubemask' in mask_name and 0 <= first < vertex_count:
                        vertex = vertices[first]
                        print('DISTORTION MASK UV', index, 'uv=', [float(vertex['UV'][i]) for i in range(2)], 'maskUV=', [float(vertex['UV3'][i]) for i in range(2)], 'amount=', float(call['DistortionAmount']), flush=True)
                vertex_base += int(call['VertexCount'])
            gdb.execute('shell import -window root ../diagnostics/praxis-distortion-fixed.png')
            gdb.execute('shell bash -c \'ffmpeg -hide_banner -loglevel warning -f x11grab -framerate 30 -video_size 1280x720 -i "$DISPLAY" -t 6 -c:v libx264 -preset ultrafast -crf 20 -pix_fmt yuv420p -y ../diagnostics/praxis-distortion-motion.mp4 >../diagnostics/praxis-distortion-motion-ffmpeg.log 2>&1 &\'')
        return False
Capture()
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 3 120
commands
silent
shell xdotool click 1
disable 3
continue
end
python
gdb.execute("run '%s?Game=UCGameplay.UCDeathmatch?bAutoNumBots=false?NumBots=0' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=480 -AA=off" % map_name)
end
