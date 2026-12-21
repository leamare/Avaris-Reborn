set pagination off
set debuginfod enabled off
set breakpoint pending on
catch load GUI.so
run -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=1450 -AA=off
sharedlibrary GUI
python
import gdb
def object_name(obj):
    inf = gdb.selected_inferior()
    table = gdb.parse_and_eval('FName::Names.Data').cast(gdb.lookup_type('FNameEntry').pointer().pointer())
    return inf.read_memory(int(table[int(obj['Name']['Index'])]) + 16, 128).tobytes().split(b'\0')[0].decode('ascii', 'replace')
def page_name(controller):
    page = controller['ActivePage']
    return object_name(page['Class']) if int(page) else 'None'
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
if $pageframe == 240 || $pageframe == 320
python
controller = gdb.parse_and_eval('this')
print('NORMAL MENU', int(gdb.parse_and_eval('$pageframe')), page_name(controller))
if page_name(controller) in ('UC2Profile', 'UC2OverlayProfile', 'GUIMessageBox'):
    gdb.execute('shell xdotool key Escape')
end
end
if $pageframe >= 360 && $pageframe <= 720 && $pageframe % 40 == 0
python
controller = gdb.parse_and_eval('this')
page = page_name(controller)
print('NORMAL MENU', int(gdb.parse_and_eval('$pageframe')), page)
if page in ('UC2Profile', 'UC2OverlayProfile', 'GUIMessageBox'):
    gdb.execute('shell xdotool key Escape')
elif page == 'UC2Arena_Character':
    gdb.execute('shell xdotool key Return')
elif page != 'None':
    gdb.execute('shell xdotool key Return')
end
end
continue
end
set $drawframe = 0
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
commands
silent
set $drawframe = $drawframe + 1
if $drawframe >= 300 && $drawframe % 100 == 0
printf "NORMAL VIEW frame=%d viewport=%d,%d scale=%f,%f offset=%d,%d fov=%f,%f actorFov=%f show=%d,%d hud=%p\n", $drawframe, Viewport->SizeX, Viewport->SizeY, Viewport->ScaleFOVX, Viewport->ScaleFOVY, Viewport->OffsetX, Viewport->OffsetY, Viewport->ScaleX, Viewport->ScaleY, Viewport->Actor->FovAngle, Viewport->bShowScene, Viewport->bShowMenu, Viewport->Actor->myHUD
end
if $drawframe == 900 || $drawframe == 1100
shell xdotool click 1
end
continue
end
set $presentframe = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands
silent
set $presentframe = $presentframe + 1
if $presentframe == 1300
shell import -window root ../diagnostics/normal-match-large-before.png
end
continue
end
set $callcount = 0
break 'FVulkanRenderInterface::DrawPrimitive(EPrimitiveType, int, int, int, int)'
commands
silent
if $presentframe == 1300 && $callcount < 6
printf "NORMAL GPU viewport=%f,%f %fx%f projection23=%f m00=%f m11=%f\n", State.ViewportX, State.ViewportY, State.ViewportWidth, State.ViewportHeight, State.Projection.M[2][3], State.Projection.M[0][0], State.Projection.M[1][1]
set $callcount = $callcount + 1
end
continue
end
break UnSplitScreenMgr.cpp:874
commands
silent
printf "INIT SCREEN configured=%d,%d\n", InitSizeX, InitSizeY
continue
end
disable 1
continue
