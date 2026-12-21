set pagination off
set debuginfod enabled off
set breakpoint pending on
catch load GUI.so
run -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=440
sharedlibrary GUI
python
import gdb
import struct
seen_movies = set()
def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')
def page_name(controller):
    return object_name(controller['ActivePage']['Class'])
def call_no_args(obj, function_name):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    index = 0
    while int(table[index]):
        entry = int(table[index])
        name = inf.read_memory(entry + 16, len(function_name) + 1).tobytes().split(b'\0')[0].decode('ascii', 'replace')
        if name == function_name:
            break
        index += 1
    scratch = int(gdb.parse_and_eval('(void*)malloc(16)'))
    inf.write_memory(scratch, struct.pack('<IIII', index, 0, 0, 0))
    function = gdb.parse_and_eval('((UObject*)%d)->FindFunction(*(FName*)%d, 0)' % (int(obj), scratch))
    if int(function):
        gdb.parse_and_eval('((UObject*)%d)->ProcessEvent((UFunction*)%d, (void*)%d, (void*)0)' % (int(obj), int(function), scratch + 8))
    else:
        print('MISSING FUNCTION', function_name)
    gdb.parse_and_eval('(void)free((void*)%d)' % scratch)
class MovieTrace(gdb.Breakpoint):
    def stop(self):
        material = gdb.parse_and_eval('Input')
        if object_name(material['Class']) != 'MovieMaterial':
            return False
        key = int(material)
        if key not in seen_movies:
            seen_movies.add(key)
            movie = material.cast(gdb.lookup_type('UMovieMaterial').pointer())
            length = int(movie['MovieFileName']['ArrayNum'])
            data = int(movie['MovieFileName']['Data'])
            filename = gdb.selected_inferior().read_memory(data, max(0, length - 1)).tobytes().decode('utf-8', 'replace')
            mask = movie['Mask']
            print('MOVIE INPUT', repr(filename), 'memory=', int(movie['bDecodeFromMemory']), 'loaded=', int(movie['bDoneBackgroundLoading']), 'error=', int(movie['bHasError']), 'mask=', object_name(mask) if int(mask) else 'None', 'additive=', int(movie['bAdditive']))
            if int(mask):
                tex = mask.cast(gdb.lookup_type('UTexture').pointer())
                print('MOVIE MASK', object_name(mask), 'format=', int(tex['Format']), 'size=', int(tex['USize']), int(tex['VSize']), 'mips=', int(tex['Mips']['ArrayNum']), 'alpha=', int(tex['bAlphaTexture']), 'masked=', int(tex['bMasked']))
        return False
MovieTrace('FVulkanRenderInterface::ApplyMaterial(UMaterial*, float)')
class SequenceTrace(gdb.Breakpoint):
    def stop(self):
        material = gdb.parse_and_eval('Input')
        if object_name(material['Class']) == 'MaterialSequence':
            selected = material.cast(gdb.lookup_type('UMaterialSequence').pointer())['Material']
            print('RANDOM SEQUENCE', object_name(selected) if int(selected) else 'None', 'alpha=', int(selected.cast(gdb.lookup_type('UTexture').pointer())['bAlphaTexture']) if int(selected) else 0)
        return False
SequenceTrace('FVulkanRenderInterface::ApplyMaterial(UMaterial*, float)')
end
set $pageframe = 0
break 'UGUIController::NativePreRender(UCanvas*)'
commands
silent
set $pageframe = $pageframe + 1
if $pageframe == 120
shell xdotool key Down
end
if $pageframe == 150
shell xdotool key Return
end
if $pageframe == 240 || $pageframe == 320 || $pageframe == 400 || $pageframe == 405 || $pageframe == 430
python
controller = gdb.parse_and_eval('this')
page = page_name(controller)
print('MENU PAGE', int(gdb.parse_and_eval('$pageframe')), page)
if page in ('UC2Profile', 'UC2OverlayProfile', 'GUIMessageBox'):
    gdb.execute('shell xdotool key Escape')
elif page == 'UC2Arena_Main':
    gdb.execute('shell import -window root ../diagnostics/preview-map-before.png')
    if int(gdb.parse_and_eval('$pageframe')) == 320:
        field = controller['ActivePage']['Class']['Children']
        names = []
        while int(field) and len(names) < 150:
            name = object_name(field)
            if 'Next' in name or 'Close' in name or 'Menu' in name:
                names.append(name)
            field = field['Next']
        print('ARENA FUNCTIONS', names)
        viewport = controller['ViewportOwner'].cast(gdb.lookup_type('UViewport').pointer())
        gdb.parse_and_eval('((UViewport*)%d)->Exec("MENUTEST UCMenu.UC2Arena_Character", *GLog)' % int(viewport))
elif page == 'UC2Arena_Character':
    if int(gdb.parse_and_eval('$pageframe')) == 405:
        gdb.execute('shell xdotool mousemove 630 323 click 1')
    if int(gdb.parse_and_eval('$pageframe')) == 430:
        gdb.execute('shell import -window root ../diagnostics/random-character-after.png')
else:
    gdb.execute('shell import -window root ../diagnostics/preview-unexpected.png')
end
end
continue
end
disable 1
continue
