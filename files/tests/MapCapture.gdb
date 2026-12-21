set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import os
map_name = os.environ['MAP_NAME']

class MapCapture(gdb.Breakpoint):
    def __init__(self):
        super().__init__('UVulkanRenderDevice::Present(UViewport*)')
        self.frames = 0
    def stop(self):
        self.frames += 1
        if self.frames != 240:
            return False
        renderer = gdb.parse_and_eval('this->RenderInterface')
        calls = renderer['Frame']['DrawCalls']['_M_impl']['_M_start']
        count = int(renderer['Frame']['DrawCalls']['_M_impl']['_M_finish'] - calls)
        found = 0
        for index in range(count):
            call = calls[index]
            shader = int(call['ShaderType'])
            texture = call['Texture']
            if not int(texture):
                continue
            found += 1
            name = texture['DebugName'] if int(texture) else ''
            address = int(name['_M_dataplus']['_M_p']) if name else 0
            text = gdb.selected_inferior().read_memory(address, 160).tobytes().split(b'\0')[0].decode('ascii', 'replace') if address else ''
            texture2 = call['Texture2']
            name2 = texture2['DebugName'] if int(texture2) else ''
            address2 = int(name2['_M_dataplus']['_M_p']) if name2 else 0
            text2 = gdb.selected_inferior().read_memory(address2, 160).tobytes().split(b'\0')[0].decode('ascii', 'replace') if address2 else ''
            print('MATERIAL DRAW', index, shader, text, 'second=', text2, 'blend=', int(call['BlendMode']), 'alphaTest=', int(call['AlphaTest']),
                'alphaRef=', float(call['AlphaRef']), 'combine=', int(call['CombineOperation']), 'distort=', float(call['DistortionAmount']), 'flags=', int(call['MaterialFlags']),
                'tint=', [float(call['Tint'][i]) for i in range(4)], 'mask=', int(call['MaskTexture']), 'opacity=', int(call['OpacityTexture']),
                'depth=', int(call['DepthTest']), int(call['DepthWrite']), flush=True)
        print('GLASS DRAW COUNT', found, flush=True)
        gdb.execute('shell import -window root ../diagnostics/%s-after.png' % map_name.lower())
        return False
MapCapture()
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
gdb.execute("run '%s?Game=UCGameplay.UCDeathmatch?bAutoNumBots=false?NumBots=0' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=300 -AA=off" % map_name)
end
