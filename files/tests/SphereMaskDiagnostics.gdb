set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
import os

class FrameCounter(gdb.Breakpoint):
    def __init__(self):
        super().__init__('UVulkanRenderDevice::Present(UViewport*)')
        self.frames = 0
    def stop(self):
        self.frames += 1
        return False
frame_counter = FrameCounter()

class SphereMaskReturn(gdb.FinishBreakpoint):
    def __init__(self, base):
        super().__init__(gdb.newest_frame(), internal=True)
        self.base = base
    def stop(self):
        vertices = gdb.parse_and_eval('this->Frame.Vertices')
        count = int(vertices['_M_impl']['_M_finish'] - vertices['_M_impl']['_M_start']) - self.base
        print('FRAME MASK VERTEX', self.base, 'count=', count, flush=True)
        bad = 0
        for index in range(count):
            vertex = vertices['_M_impl']['_M_start'][self.base + index]
            uv = [float(vertex['UV3'][i]) for i in range(2)]
            if index == 0 or abs(uv[0]) > 2.0 or abs(uv[1]) > 2.0:
                print('FRAME MASK UV', index, uv, flush=True)
                bad += 1
                if bad >= 8:
                    break
        return False

class SphereMaskTrace(gdb.Breakpoint):
    def __init__(self):
        super().__init__('FVulkanRenderInterface::ReadStreams(FMatrix const&, int&)')
        self.samples = 0
    def stop(self):
        if frame_counter.frames < int(os.environ.get('SPHERE_FRAME', '0')):
            return False
        material = gdb.parse_and_eval('this->Material')
        if int(material['ShaderType']) != 13 or int(material['MaskEnvMap']) != 2:
            return False
        self.samples += 1
        vertices = gdb.parse_and_eval('this->Frame.Vertices')
        base = int(vertices['_M_impl']['_M_finish'] - vertices['_M_impl']['_M_start'])
        SphereMaskReturn(base)
        matrix = material['MaskTextureTransform']['M']
        print('MASK MATRIX', [[float(matrix[row][column]) for column in range(4)] for row in range(4)], flush=True)
        local = gdb.parse_and_eval('this->State.Local.M')
        camera = gdb.parse_and_eval('this->State.Camera.M')
        print('MASK LOCAL TRANSLATION', [float(local[3][i]) for i in range(4)], flush=True)
        print('MASK CAMERA TRANSLATION', [float(camera[3][i]) for i in range(4)], flush=True)
        if self.samples >= 4:
            self.enabled = False
        return False
SphereMaskTrace()
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 3 120
commands
silent
shell xdotool click 1
disable 3
continue
end
run 'DM-Praxis?Game=UCGameplay.UCDeathmatch?bAutoNumBots=false?NumBots=0' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=300 -AA=off
