set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
seen = 0
class FontTrace(gdb.Breakpoint):
    def stop(self):
        global seen
        texture = gdb.parse_and_eval('Material.Texture')
        if not int(texture):
            return False
        ptr = int(gdb.parse_and_eval('Material.Texture->DebugName._M_dataplus._M_p'))
        name = gdb.selected_inferior().read_memory(ptr, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')
        if ('SuiGeneris' in name or 'Font' in name) and seen < 50:
            seen += 1
            print('FONT MATERIAL', name, 'blend=', int(gdb.parse_and_eval('Material.BlendMode')), 'alphaRef=', float(gdb.parse_and_eval('Material.AlphaRef')))
        return False
FontTrace('FVulkanRenderInterface::DrawPrimitive')
end
run -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=180 -AA=off -CAPTURE=../diagnostics/main-menu-text-trace.bmp
