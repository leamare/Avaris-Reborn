set pagination off
set debuginfod enabled off
set breakpoint pending on
set $musiccalls = 0
set $volumecalls = 0
break 'UALAudioSubsystem::PlayMusic(FString, float)'
commands
silent
set $musiccalls = $musiccalls + 1
printf "AUDIO MUSIC CALL categories=%f,%f,%f,%f\n", this->CategoryVolumes[0], this->CategoryVolumes[1], this->CategoryVolumes[2], this->CategoryVolumes[3]
set $defaults = (UPlayerProfile*)UPlayerProfile::StaticClass()->GetDefaultObject()
printf "AUDIO DEFAULT PROFILE music=%f fx=%f voice=%f\n", $defaults->MusicVolume, $defaults->SoundFXVolume, $defaults->VoiceVolume
continue
end
break 'UALAudioSubsystem::SetCategoryVolume(UAudioSubsystem::EVolumeCategory, float)'
commands
silent
if $volumecalls < 30
printf "AUDIO VOLUME category=%d value=%f\n", Category, NewVolume
end
set $volumecalls = $volumecalls + 1
continue
end
break 'UGameEngine::Draw(UViewport*, float, int, unsigned char*, int*)'
ignore 3 120
commands
silent
shell xdotool click 1
disable 3
continue
end
break 'UVulkanRenderDevice::Present(UViewport*)'
commands
silent
if Viewport->Actor->Level->Game && Viewport->Actor->Level->Game->GameReplicationInfo && Viewport->Actor->Level->Game->GameReplicationInfo->bMatchHasBegun
set $audio = (UALAudioSubsystem*)UEngine::GEngine->Audio
printf "AUDIO MATCH categories=%f,%f,%f,%f musicCalls=%d volumeCalls=%d\n", $audio->CategoryVolumes[0], $audio->CategoryVolumes[1], $audio->CategoryVolumes[2], $audio->CategoryVolumes[3], $musiccalls, $volumecalls
disable 4
end
continue
end
run 'CTF-Aqueduct?Game=UCGameplay.UCDeathmatch?bAutoNumBots=true?NumBots=1' -INI=Default.ini -USERINI=Smoke.ini -windowed -nosplash -LOG -nohomedir -EXITFRAMES=350 -AA=off
