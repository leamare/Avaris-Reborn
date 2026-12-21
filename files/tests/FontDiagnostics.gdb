set pagination off
set debuginfod enabled off
set breakpoint pending on
python
import gdb
def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')
end
set $presentframe = 0
set $matchframe = 0
set $fontlogs = 160
break 'UVulkanRenderDevice::Present(UViewport*)'
commands 1
silent
set $presentframe = $presentframe + 1
if !$matchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $matchframe = $presentframe
disable 2
shell xdotool key Tab
shell xdotool type 'set UCHUD bDebugNumbers true'
shell xdotool key Return
end
if $matchframe && $presentframe == $matchframe + 60
printf "DEBUG NUMBERS=%d\n", ((AUCHUD*)Viewport->Actor->myHUD)->bDebugNumbers
shell xdotool keyup o
shell import -window root ../diagnostics/debug-text-after.png
shell xdotool key Tab
shell xdotool type 'quit'
shell xdotool key Return
end
continue
end
break 'UCanvas::DrawTile(UMaterial*, float, float, float, float, float, float, float, float, float, FPlane, int, int, FMatrix*)'
commands 2
silent
if $matchframe && $fontlogs < 160
printf "FONT TILE %s xywh=%f,%f,%f,%f uv=%f,%f,%f,%f alpha=%f style=%d\n", ((FNameEntry**)FName::Names.Data)[Material->Name.Index]->Name, X, Y, XL, YL, U, V, UL, VL, DrawColor.W, this->Style
set $fontlogs = $fontlogs + 1
end
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 3 120
commands 3
silent
shell xdotool click 1
disable 3
continue
end
python
class FontFormatBreakpoint(gdb.Breakpoint):
    def __init__(self):
        super().__init__('FVulkanRenderInterface::GetTexture(FBaseTexture*, UMovieMaterial*, float)')
        self.seen = set()
    def stop(self):
        try:
            source = gdb.parse_and_eval('Texture->GetTextureInterface()->GetUTexture()')
            if not int(source):
                return False
            name = object_name(source)
            if ('SuiGeneris' not in name and 'Warfare' not in name and 'Font' not in name) or name in self.seen:
                return False
            self.seen.add(name)
            if len(self.seen) >= 3:
                self.enabled = False
            print('FONT FORMAT', name, 'format=', int(source['Format']), 'size=', int(source['USize']), int(source['VSize']),
                  'mips=', int(source['Mips']['ArrayNum']), 'alpha=', int(source['bAlphaTexture']), 'masked=', int(source['bMasked']), flush=True)
        except gdb.error as error:
            print('FONT PROBE', error, flush=True)
        return False
FontFormatBreakpoint()
end
catch load VulkanDrv.so
commands 5
silent
sharedlibrary VulkanDrv
disable 5
continue
end
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=300 -AA=off
