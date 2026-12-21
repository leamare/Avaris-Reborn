set breakpoint pending on
break UVulkanRenderDevice::Present
ignore 1 30
run -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=120
call (void)((USDLClient*)Viewport->GetOuter())->ShutdownAfterError()
disable 1
set GIsRequestingExit=1
continue
