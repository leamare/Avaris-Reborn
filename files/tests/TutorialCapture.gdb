set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import os

map_name = os.environ.get('MAP_NAME', 'TUT-AdvMovement')
capture_tag = os.environ.get('CAPTURE_TAG', 'before')

class TutorialCapture(gdb.Breakpoint):
    def __init__(self):
        super().__init__('UVulkanRenderDevice::Present(UViewport*)')
        self.frames = 0
        self.match = 0
    def stop(self):
        self.frames += 1
        actor = gdb.parse_and_eval('Viewport->Actor')
        game = actor['Level']['Game']
        if not self.match and int(game) and int(game['GameReplicationInfo']) and int(game['GameReplicationInfo']['bMatchHasBegun']):
            self.match = self.frames
            gdb.execute('shell bash -c \'ffmpeg -hide_banner -loglevel warning -f x11grab -framerate 30 -video_size 1280x720 -i "$DISPLAY" -t 12 -c:v libx264 -preset ultrafast -crf 20 -pix_fmt yuv420p -y ../diagnostics/%s-%s-motion.mp4 >../diagnostics/%s-%s-motion-ffmpeg.log 2>&1 &\'' % (map_name.lower(), capture_tag, map_name.lower(), capture_tag))
        if self.match and self.frames == self.match + 60:
            actor = gdb.parse_and_eval('Viewport->Actor')
            print('TUTORIAL CAMERA', [float(actor['Location'][axis]) for axis in ('X', 'Y', 'Z')], int(actor['Rotation']['Yaw']), int(actor['Rotation']['Pitch']), flush=True)
            renderer = gdb.parse_and_eval('this->RenderInterface')
            frame = renderer['Frame']
            calls = int(frame['DrawCalls']['_M_impl']['_M_finish'] - frame['DrawCalls']['_M_impl']['_M_start'])
            vertices = int(frame['Vertices']['_M_impl']['_M_finish'] - frame['Vertices']['_M_impl']['_M_start'])
            print('TUTORIAL FRAME', calls, vertices, flush=True)
            start = frame['DrawCalls']['_M_impl']['_M_start']
            vertex_data = frame['Vertices']['_M_impl']['_M_start']
            index_data = frame['Indices']['_M_impl']['_M_start']
            for index in range(calls):
                call = start[index]
                texture = call['Texture']
                name = texture['DebugName'] if int(texture) else ''
                address = int(name['_M_dataplus']['_M_p']) if name else 0
                text = gdb.selected_inferior().read_memory(address, 160).tobytes().split(b'\0')[0].decode('ascii', 'replace') if address else ''
                print('TUTORIAL MATERIAL', index, text, 'shader=', int(call['ShaderType']), 'flags=', int(call['MaterialFlags']), 'tint=', [float(call['Tint'][i]) for i in range(4)], 'lightmap=', int(call['LightmapTexture']), 'lightScale=', float(call['LightmapScale']), 'lightingOnly=', int(call['LightingOnly']), 'blend=', int(call['BlendMode']), 'depth=', int(call['DepthTest']), int(call['DepthWrite']), 'layer=', int(call['Layer']), 'colorWrite=', int(call['ColorWriteEnable']), 'query=', int(call['OcclusionQuery']), 'vertices=', int(call['VertexCount']), 'viewport=', [float(call['Viewport'][i]) for i in range(4)], 'specular=', int(call['SpecularTexture']), 'emissiveMask=', int(call['SpecularMaskTexture']), flush=True)
                if index < 22 and int(call['IndexCount']):
                    vertex = vertex_data[int(index_data[int(call['FirstIndex'])])]
                    print('TUTORIAL VERTEX', index, 'color=', hex(int(vertex['Color'])), 'position=', [float(vertex['Position'][i]) for i in range(4)], 'uv=', [float(vertex['UV'][i]) for i in range(2)], 'lightUV=', [float(vertex['UV4'][i]) for i in range(2)], flush=True)
            gdb.execute('shell import -window root ../diagnostics/%s-%s.png' % (map_name.lower(), capture_tag))
        if self.match and self.frames - self.match in (60, 180, 360):
            gdb.execute('shell import -window root ../diagnostics/%s-%s-%d.png' % (map_name.lower(), capture_tag, self.frames - self.match))
        return False
TutorialCapture()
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
gdb.execute("run '%s' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=900 -AA=off" % map_name)
end
