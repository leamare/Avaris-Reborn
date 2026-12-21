set pagination off
set debuginfod enabled off
set breakpoint pending on
set $presentframe = 0
set $matchframe = 0
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
commands
silent
shell xdotool click 1
disable 1
continue
end
ignore 1 120
break 'UVulkanRenderDevice::Present(UViewport*)'
commands
silent
set $presentframe = $presentframe + 1
if !$matchframe && Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $matchframe = $presentframe
end
if $matchframe && $presentframe == $matchframe + 30
shell xdotool key Tab
shell xdotool type 'MUSIC SONG=Adoratrice'
shell xdotool key Return
end
if $matchframe && $presentframe == $matchframe + 60
set $audio = (UALAudioSubsystem*)UEngine::GEngine->Audio
set $cue = (FName*)malloc(4)
call $cue->Construct("A_Gameplay.LockOff", 1)
call $audio->PlaySoundCue(Viewport->Actor, *$cue, 1, 0.0)
call (void)free($cue)
end
if $matchframe && $presentframe == $matchframe + 70
set $audio = (UALAudioSubsystem*)UEngine::GEngine->Audio
set $level = Viewport->Actor->XLevel
set $actors = (AActor**)$level->Actors.Data
set $actorindex = $level->iFirstDynamicActor
set $otheractor = $actors[$actorindex]
while !$otheractor || $otheractor == Viewport->Actor || $otheractor == Viewport->Actor->ViewTarget
set $actorindex = $actorindex + 1
set $otheractor = $actors[$actorindex]
end
set $cue = (FName*)malloc(4)
call $cue->Construct("A_Gameplay.LockOff", 1)
set $otheractor->Location = Viewport->Actor->ViewTarget->Location
call $audio->PlaySoundCue($otheractor, *$cue, 1, 0.0)
set $testsource = ($audio->Effects._M_impl._M_finish - 1)->Source
call (void)free($cue)
end
if $matchframe && $presentframe == $matchframe + 80
set $audio = (UALAudioSubsystem*)UEngine::GEngine->Audio
call $audio->SetCategoryVolume(UAudioSubsystem::VOLUME_FX, 0.25)
end
if $matchframe && $presentframe == $matchframe + 100
set $audio = (UALAudioSubsystem*)UEngine::GEngine->Audio
set $effectcount = $audio->Effects._M_impl._M_finish - $audio->Effects._M_impl._M_start
printf "AUDIO effects=%d musicSource=%u musicPaused=%d\n", $effectcount, $audio->MusicSource, $audio->MusicPaused
if $effectcount > 0
printf "AUDIO firstEffect positional=%d source=%u\n", $audio->Effects._M_impl._M_start->Positional, $audio->Effects._M_impl._M_start->Source
end
set $effectindex = 0
while $effectindex < $effectcount
if $audio->Effects._M_impl._M_start[$effectindex].Source == $testsource
printf "AUDIO positionalTest positional=%d source=%u\n", $audio->Effects._M_impl._M_start[$effectindex].Positional, $testsource
set $gain = (float*)malloc(4)
call (void)alGetSourcef($testsource, 0x100a, $gain)
printf "AUDIO positionalTest gain=%f cachedGain=%f expected=%f\n", *$gain, $audio->Effects._M_impl._M_start[$effectindex].Gain, 0.25 * $audio->Effects._M_impl._M_start[$effectindex].Distance.AuthoredGain
call (void)free($gain)
end
set $effectindex = $effectindex + 1
end
end
continue
end
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=400 -AA=off
