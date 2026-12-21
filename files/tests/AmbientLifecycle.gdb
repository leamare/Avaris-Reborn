set pagination off
set debuginfod enabled off
set breakpoint pending on
set $presentframe = 0
set $matchframe = 0
set $testsource = 0
break 'UVulkanRenderDevice::Present(UViewport*)'
commands
silent
set $presentframe = $presentframe + 1
if !$matchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $matchframe = $presentframe
end
if $matchframe && $presentframe == $matchframe + 30
set $audio = (UALAudioSubsystem*)UEngine::GEngine->Audio
set $cue = (FName*)malloc(4)
call $cue->Construct("A_Weapon.ST_FireLoop", 1)
call $audio->PlaySoundCue(Viewport->Actor, *$cue, 1, 0.0)
set $testsource = ($audio->Effects._M_impl._M_finish - 1)->Source
printf "AMBIENT START source=%u cue=A_Weapon.ST_FireLoop\n", $testsource
call (void)free($cue)
end
if $matchframe && $presentframe == $matchframe + 90
set $cue = (FName*)malloc(4)
call $cue->Construct("None", 1)
call $audio->PlaySoundCue(Viewport->Actor, *$cue, 1, 0.0)
printf "AMBIENT STOP issued with None\n"
call (void)free($cue)
end
if $matchframe && $presentframe == $matchframe + 120
set $effectcount = $audio->Effects._M_impl._M_finish - $audio->Effects._M_impl._M_start
set $effectindex = 0
set $active = 0
while $effectindex < $effectcount
if $audio->Effects._M_impl._M_start[$effectindex].Source == $testsource
set $active = 1
printf "AMBIENT SURVIVOR cueIndex=%d gain=%f\n", $audio->Effects._M_impl._M_start[$effectindex].Cue.Index, $audio->Effects._M_impl._M_start[$effectindex].Gain
end
set $effectindex = $effectindex + 1
end
printf "AMBIENT AFTER NONE source=%u active=%d expected=0\n", $testsource, $active
end
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 2 120
commands
silent
shell xdotool click 1
disable 2
continue
end
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=400 -AA=off
