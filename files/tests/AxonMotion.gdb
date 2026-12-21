set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import os

def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')

class AxonMotion(gdb.Breakpoint):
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
            print('MOTION MATCH', self.match, flush=True)
        if not self.match:
            return False
        relative = self.frames - self.match
        if relative == 1:
            print('MOTION CHARACTER', gdb.parse_and_eval('Viewport->Actor->Pawn->GetClass()->GetName()'), flush=True)
            gdb.execute('shell bash -c \'ffmpeg -hide_banner -loglevel warning -f x11grab -framerate 30 -video_size 1280x720 -i "$DISPLAY" -t 20 -c:v libx264 -preset ultrafast -crf 20 -pix_fmt yuv420p -y ../diagnostics/axon-continuous.mp4 >../diagnostics/axon-continuous-ffmpeg.log 2>&1 &\'')
        if relative == 10:
            gdb.execute("shell bash -c 'for i in {1..50}; do xdotool mousemove_relative -- 10 0; sleep 0.04; done' &")
        if relative == 70:
            gdb.execute('shell xdotool keydown w')
            gdb.execute("shell bash -c 'for i in {1..50}; do xdotool mousemove_relative -- -10 0; sleep 0.04; done' &")
        if relative == 130:
            gdb.execute('shell xdotool keyup w')
        if relative == 30:
            objects = gdb.parse_and_eval('UObject::GObjObjects')
            object_data = objects['Data'].cast(gdb.lookup_type('UObject').pointer().pointer())
            for index in range(int(objects['ArrayNum'])):
                obj = object_data[index]
                if not int(obj) or object_name(obj) not in ('Necris_Female_Head_PShd', 'NeF_Body_Lauren_Pshader'):
                    continue
                skin = obj.cast(gdb.lookup_type('UPSSkinShader').pointer())
                print('LAUREN MATERIAL', object_name(obj), 'class=', object_name(obj['Class']),
                    'base=', int(skin['BaseShaderType']), 'pixel=', int(skin['PixelShaderType']), 'specLight=', int(skin['bUseLightingForSpecular']),
                    'color=', [int(skin['Color'][channel]) for channel in ('B','G','R','A')], flush=True)
                for member in ('Diffuse', 'Specular', 'RimLight'):
                    texture = skin[member]
                    if int(texture):
                        print('LAUREN INPUT', member, object_name(texture), 'class=', object_name(texture['Class']), flush=True)
                        if object_name(texture['Class']) == 'TexEnvMap':
                            env_map = texture.cast(gdb.lookup_type('UTexEnvMap').pointer())
                            print('LAUREN ENVMAP TYPE', member, int(env_map['EnvMapType']), flush=True)
                        if object_name(texture['Class']) == 'Texture':
                            raw_texture = texture.cast(gdb.lookup_type('UTexture').pointer())
                            print('LAUREN FORMAT', member, int(raw_texture['Format']),
                                'alpha=', int(raw_texture['bAlphaTexture']), 'masked=', int(raw_texture['bMasked']), flush=True)
                    else:
                        print('LAUREN INPUT', member, 'NULL', flush=True)
        if relative % 15 == 0:
            renderer = gdb.parse_and_eval('this->RenderInterface')
            frame = renderer['Frame']
            vertices = int(frame['Vertices']['_M_impl']['_M_finish'] - frame['Vertices']['_M_impl']['_M_start'])
            calls = int(frame['DrawCalls']['_M_impl']['_M_finish'] - frame['DrawCalls']['_M_impl']['_M_start'])
            print('MOTION FRAME', relative, 'yaw=', int(actor['Rotation']['Yaw']), 'pitch=', int(actor['Rotation']['Pitch']), 'vertices=', vertices, 'calls=', calls, flush=True)
            if relative % 30 == 0:
                start = frame['DrawCalls']['_M_impl']['_M_start']
                seen = set()
                for index in range(calls):
                    call = start[index]
                    shader = int(call['ShaderType'])
                    texture = call['Texture']
                    if not int(texture) or not (18 <= shader <= 26):
                        continue
                    name = texture['DebugName']
                    address = int(name['_M_dataplus']['_M_p'])
                    text = gdb.selected_inferior().read_memory(address, 160).tobytes().split(b'\0')[0].decode('ascii', 'replace') if address else ''
                    key = (shader, text, int(call['MaterialFlags']))
                    if key not in seen:
                        seen.add(key)
                        print('MOTION SKIN', shader, text, 'flags=', int(call['MaterialFlags']), 'tint=', [float(call['Tint'][i]) for i in range(4)], flush=True)
        return False
AxonMotion()
end
break 'UVulkanRenderDevice::Exit(UViewport*)'
commands
silent
printf "SHUTDOWN render device\n"
continue
end
break 'FVulkanContext::Shutdown()'
commands
silent
printf "SHUTDOWN context\n"
continue
end
break 'vkDeviceWaitIdle'
commands
silent
printf "SHUTDOWN wait idle\n"
continue
end
break 'FVulkanContext::DestroyGraphicsResources()'
commands
silent
printf "SHUTDOWN graphics resources\n"
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 6 120
commands
silent
shell xdotool click 1
disable 6
continue
end
run 'DM-AxonCompressor?Class=UCCharacters.UCPawn_Necris_Lauren?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=700 -AA=off
