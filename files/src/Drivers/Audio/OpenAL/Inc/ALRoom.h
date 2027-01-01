// How a place sounds: the reverb of the zone that the player is in.
#pragma once

#include <AL/al.h>
#include <AL/alc.h>
#include <AL/efx.h>

// The names that a zone of a map can have, in the order of EZoneAudioEffect.
enum ERoom
{
	ROOM_Default, ROOM_Default2, ROOM_Generic, ROOM_PaddedCell, ROOM_Room, ROOM_Bathroom, ROOM_LivingRoom, ROOM_StoneRoom,
	ROOM_Auditorium, ROOM_ConcertHall, ROOM_Cave, ROOM_Arena, ROOM_Hangar, ROOM_CarpetedHallway, ROOM_Hallway, ROOM_StoneCorridor,
	ROOM_Alley, ROOM_Forest, ROOM_City, ROOM_Mountains, ROOM_Quarry, ROOM_Plain, ROOM_ParkingLot, ROOM_SewerPipe, ROOM_Underwater,
	ROOM_NoReverb, ROOM_Max
};

class FRoomSound
{
public:
	// Needs the current context. Without the extension of OpenAL nothing has an echo.
	bool Init(ALCdevice* Device);
	void Destroy();

	// The room changes within half a second, so that the sounds that are heard at a door do not jump.
	void Update(int Room, float Seconds);

	// Sounds in the world have an echo, those of the menu, the announcer and the music do not.
	void Connect(ALuint Source) const;

	// The echo gets quieter with the distance more slowly than the sound itself. Returns what both have in common.
	float Place(ALuint Source, float Attenuation) const;

private:
	enum { Places = 2 };
	struct FPlace
	{
		ALuint	Slot = 0, Effect = 0;
		int		Room = ROOM_NoReverb;
		float	Loudness = 0.f;
	};
	FPlace	Rooms[Places];
	int		Current = 0;
	ALuint	DirectFilter = 0;

	LPALGENEFFECTS					GenEffects = nullptr;
	LPALDELETEEFFECTS				DeleteEffects = nullptr;
	LPALEFFECTI						Effecti = nullptr;
	LPALEFFECTF						Effectf = nullptr;
	LPALGENFILTERS					GenFilters = nullptr;
	LPALDELETEFILTERS				DeleteFilters = nullptr;
	LPALFILTERI						Filteri = nullptr;
	LPALFILTERF						Filterf = nullptr;
	LPALGENAUXILIARYEFFECTSLOTS		GenSlots = nullptr;
	LPALDELETEAUXILIARYEFFECTSLOTS	DeleteSlots = nullptr;
	LPALAUXILIARYEFFECTSLOTI		Sloti = nullptr;
	LPALAUXILIARYEFFECTSLOTF		Slotf = nullptr;

	void Furnish(FPlace& Place, int Room);
};
