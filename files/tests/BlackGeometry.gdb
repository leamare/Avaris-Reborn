set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import struct

class BlackGeometry(gdb.Breakpoint):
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
        if not self.match or self.frames != self.match + 60:
            return False
        gdb.execute('shell import -window root ../diagnostics/black-geometry-before.png')
        renderer = gdb.parse_and_eval('this->RenderInterface')
        frame = renderer['Frame']
        vstart = int(frame['Vertices']['_M_impl']['_M_start'])
        vend = int(frame['Vertices']['_M_impl']['_M_finish'])
        stride = int(gdb.parse_and_eval('sizeof(FVulkanVertex)'))
        vertices = gdb.selected_inferior().read_memory(vstart, vend - vstart).tobytes() if vend > vstart else b''
        istart = int(frame['Indices']['_M_impl']['_M_start'])
        iend = int(frame['Indices']['_M_impl']['_M_finish'])
        indices = gdb.selected_inferior().read_memory(istart, iend - istart).tobytes() if iend > istart else b''
        calls = frame['DrawCalls']['_M_impl']['_M_start']
        count = int(frame['DrawCalls']['_M_impl']['_M_finish'] - calls)
        print('BLACK GEOMETRY FRAME', self.frames - self.match, 'calls=', count, 'vertices=', len(vertices) // stride)
        for callindex in range(count):
            call = calls[callindex]
            if not int(call['ColorWriteEnable']) or int(call['Layer']):
                continue
            first = int(call['FirstIndex'])
            number = int(call['IndexCount'])
            if number:
                ids = struct.unpack_from('<%dI' % number, indices, first * 4)
            else:
                firstv = int(call['FirstVertex'])
                number = int(call['VertexCount'])
                ids = range(firstv, firstv + number)
            if not number:
                continue
            coords = []
            for vertex in ids:
                if vertex < 0 or vertex >= len(vertices) // stride:
                    continue
                x,y,z,w = struct.unpack_from('<4f', vertices, vertex * stride)
                if abs(w) < 0.000001:
                    continue
                vx,vy,vw,vh = [float(call['Viewport'][i]) for i in range(4)]
                coords.append(((x / w + 1.) * .5 * vw + vx, (y / w + 1.) * .5 * vh + vy, z / w, w))
            if not coords:
                continue
            bounds = (min(p[0] for p in coords), max(p[0] for p in coords), min(p[1] for p in coords), max(p[1] for p in coords))
            area = max(0., bounds[1] - bounds[0]) * max(0., bounds[3] - bounds[2])
            hits = []
            if not int(call['Topology']):
                for point in [(604,365),(640,280),(415,490),(930,270),(925,390),(955,420),(650,20),(915,300),(885,355)]:
                    for triangle in range(0, len(coords) - 2, 3):
                        a,b,c = coords[triangle:triangle + 3]
                        if a[3] <= 0. or b[3] <= 0. or c[3] <= 0.:
                            continue
                        denominator = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
                        if abs(denominator) < 0.00001:
                            continue
                        first = ((b[1] - c[1]) * (point[0] - c[0]) + (c[0] - b[0]) * (point[1] - c[1])) / denominator
                        second = ((c[1] - a[1]) * (point[0] - c[0]) + (a[0] - c[0]) * (point[1] - c[1])) / denominator
                        third = 1. - first - second
                        if min(first, second, third) >= -0.0001:
                            corners = ids[triangle:triangle + 3]
                            weights = (first, second, third)
                            uv = [0., 0.]
                            colors = []
                            for corner, weight in zip(corners, weights):
                                if corner < 0 or corner >= len(vertices) // stride:
                                    continue
                                texuv = struct.unpack_from('<2f', vertices, corner * stride + 20)
                                uv[0] += texuv[0] * weight
                                uv[1] += texuv[1] * weight
                                colors.append('%08x' % struct.unpack_from('<I', vertices, corner * stride + 16)[0])
                            hits.append({'point': point, 'triangle': triangle // 3, 'uv': uv, 'colors': colors})
                            break
            target = bool(hits)
            texture = call['Texture']
            if not target and (int(texture) or area < 1500):
                continue
            def debug_name(member):
                pointer = call[member]
                if not int(pointer):
                    return 'NULL'
                if int(pointer['RenderTarget']):
                    return 'TARGET=%dx%d,layout=%d' % (int(pointer['Width']), int(pointer['Height']), int(pointer['Layout']))
                value = pointer['DebugName']
                address = int(value['_M_dataplus']['_M_p'])
                if not address:
                    return 'TARGET=%dx%d,rt=%d,layout=%d' % (int(pointer['Width']), int(pointer['Height']), int(pointer['RenderTarget']), int(pointer['Layout']))
                return gdb.selected_inferior().read_memory(address, 160).tobytes().split(b'\0')[0].decode('ascii', 'replace')
            print('DRAW', callindex, 'target=', target, 'hits=', hits, 'bounds=', tuple(round(v,1) for v in bounds),
                  'texture=', debug_name('Texture'), 'second=', debug_name('Texture2'),
                  'blend=', int(call['BlendMode']), 'depth=', int(call['DepthTest']), int(call['DepthWrite']),
                  'shader=', int(call['ShaderType']), 'combine=', int(call['CombineOperation']),
                  'alphaOp=', int(call['AlphaOperation']), 'alphaRef=', float(call['AlphaRef']),
                  'lightmap=', debug_name('LightmapTexture'), 'layer=', int(call['Layer']),
                  'tint=', [float(call['Tint'][i]) for i in range(4)],
                  'stencil=', int(call['StencilTest']), int(call['StencilReference']), int(call['StencilPass']))
        self.enabled = False
        return False
BlackGeometry()
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 2 120
commands
silent
shell xdotool click 1
disable 2
continue
end
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=500 -AA=off
