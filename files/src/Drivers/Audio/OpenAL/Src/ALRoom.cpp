// How a place sounds: the reverb of the zone that the player is in.
#include "ALRoom.h"

#include <algorithm>
#include <cmath>

// The environments of I3DL2, which the Xbox and the zones of the maps have them from. Levels are in hundredths of a decibel,
// times in seconds, the last two in percent.
struct FRoomShape
{
	float Level, TrebleLevel, Decay, TrebleDecay, Reflections, ReflectionsDelay, Echo, EchoDelay, Diffusion, Density;
};

static const float Silence = -10000.f;

static const FRoomShape Shapes[ROOM_Max] =
{
	{ Silence },
	{ Silence },
	{ -1000,  -100,  1.49f, 0.83f,  -2602, 0.007f,   200, 0.011f, 100, 100 },	// Generic
	{ -1000, -6000,  0.17f, 0.10f,  -1204, 0.001f,   207, 0.002f, 100, 100 },	// PaddedCell
	{ -1000,  -454,  0.40f, 0.83f,  -1646, 0.002f,    53, 0.003f, 100, 100 },	// Room
	{ -1000, -1200,  1.49f, 0.54f,   -370, 0.007f,  1030, 0.011f, 100,  60 },	// Bathroom
	{ -1000, -6000,  0.50f, 0.10f,  -1376, 0.003f, -1104, 0.004f, 100, 100 },	// LivingRoom
	{ -1000,  -300,  2.31f, 0.64f,   -711, 0.012f,    83, 0.017f, 100, 100 },	// StoneRoom
	{ -1000,  -476,  4.32f, 0.59f,   -789, 0.020f,  -289, 0.030f, 100, 100 },	// Auditorium
	{ -1000,  -500,  3.92f, 0.70f,  -1230, 0.020f,    -2, 0.029f, 100, 100 },	// ConcertHall
	{ -1000,     0,  2.91f, 1.30f,   -602, 0.015f,  -302, 0.022f, 100, 100 },	// Cave
	{ -1000,  -698,  7.24f, 0.33f,  -1166, 0.020f,    16, 0.030f, 100, 100 },	// Arena
	{ -1000, -1000, 10.05f, 0.23f,   -602, 0.020f,   198, 0.030f, 100, 100 },	// Hangar
	{ -1000, -4000,  0.30f, 0.10f,  -1831, 0.002f, -1630, 0.030f, 100, 100 },	// CarpetedHallway
	{ -1000,  -300,  1.49f, 0.59f,  -1219, 0.007f,   441, 0.011f, 100, 100 },	// Hallway
	{ -1000,  -237,  2.70f, 0.79f,  -1214, 0.013f,   395, 0.020f, 100, 100 },	// StoneCorridor
	{ -1000,  -270,  1.49f, 0.86f,  -1204, 0.007f,    -4, 0.011f, 100, 100 },	// Alley
	{ -1000, -3300,  1.49f, 0.54f,  -2560, 0.162f,  -613, 0.088f,  79, 100 },	// Forest
	{ -1000,  -800,  1.49f, 0.67f,  -2273, 0.007f, -2217, 0.011f,  50, 100 },	// City
	{ -1000, -2500,  1.49f, 0.21f,  -2780, 0.300f, -2014, 0.100f,  27, 100 },	// Mountains
	{ -1000, -1000,  1.49f, 0.83f, Silence, 0.061f,  500, 0.025f, 100, 100 },	// Quarry
	{ -1000, -2000,  1.49f, 0.50f,  -2466, 0.179f, -2514, 0.100f,  21, 100 },	// Plain
	{ -1000,     0,  1.65f, 1.50f,  -1363, 0.008f, -1153, 0.012f, 100, 100 },	// ParkingLot
	{ -1000, -1000,  2.81f, 0.14f,    429, 0.014f,   648, 0.021f,  80,  60 },	// SewerPipe
	{ -1000, -4000,  1.49f, 0.10f,   -449, 0.007f,  1700, 0.011f, 100, 100 },	// Underwater
	{ Silence },
};

static float Gain(float Level)
{
	return Level <= Silence ? 0.f : std::pow(10.f, Level / 2000.f);
}

static bool HasEcho(int Room)
{
	return Shapes[Room].Level > Silence;
}

template <class T> static bool Load(T& Function, const char* Name)
{
	Function = reinterpret_cast<T>(alGetProcAddress(Name));
	return Function != nullptr;
}

bool FRoomSound::Init(ALCdevice* Device)
{
	Destroy();
	ALCint Sends = 0;
	if (alcIsExtensionPresent(Device, ALC_EXT_EFX_NAME))
		alcGetIntegerv(Device, ALC_MAX_AUXILIARY_SENDS, 1, &Sends);
	if (Sends < Places)
		return false;
	const bool Loaded =
		Load(GenEffects, "alGenEffects") && Load(DeleteEffects, "alDeleteEffects") && Load(Effecti, "alEffecti") && Load(Effectf, "alEffectf") &&
		Load(GenFilters, "alGenFilters") && Load(DeleteFilters, "alDeleteFilters") && Load(Filteri, "alFilteri") && Load(Filterf, "alFilterf") &&
		Load(GenSlots, "alGenAuxiliaryEffectSlots") && Load(DeleteSlots, "alDeleteAuxiliaryEffectSlots") &&
		Load(Sloti, "alAuxiliaryEffectSloti") && Load(Slotf, "alAuxiliaryEffectSlotf");
	if (!Loaded)
		return false;

	alGetError();
	GenFilters(1, &DirectFilter);
	Filteri(DirectFilter, AL_FILTER_TYPE, AL_FILTER_LOWPASS);
	for (FPlace& Place : Rooms)
	{
		GenEffects(1, &Place.Effect);
		Effecti(Place.Effect, AL_EFFECT_TYPE, AL_EFFECT_REVERB);
		GenSlots(1, &Place.Slot);
		Slotf(Place.Slot, AL_EFFECTSLOT_GAIN, 0.f);
		// Distances are not in meters here, Place() cares for them.
		Sloti(Place.Slot, AL_EFFECTSLOT_AUXILIARY_SEND_AUTO, AL_FALSE);
	}
	if (alGetError() == AL_NO_ERROR)
		return true;
	Destroy();
	return false;
}

void FRoomSound::Destroy()
{
	for (FPlace& Place : Rooms)
	{
		if (Place.Slot)
			DeleteSlots(1, &Place.Slot);
		if (Place.Effect)
			DeleteEffects(1, &Place.Effect);
		Place = FPlace();
	}
	if (DirectFilter)
		DeleteFilters(1, &DirectFilter);
	DirectFilter = 0;
	Current = 0;
}

void FRoomSound::Furnish(FPlace& Place, int Room)
{
	Place.Room = Room;
	const FRoomShape& Shape = Shapes[Room];
	const struct { ALenum Name; float Value, Lowest, Highest; } Values[] =
	{
		{ AL_REVERB_DENSITY,				Shape.Density / 100.f,			AL_REVERB_MIN_DENSITY,					AL_REVERB_MAX_DENSITY },
		{ AL_REVERB_DIFFUSION,				Shape.Diffusion / 100.f,		AL_REVERB_MIN_DIFFUSION,				AL_REVERB_MAX_DIFFUSION },
		{ AL_REVERB_GAIN,					Gain(Shape.Level),				AL_REVERB_MIN_GAIN,						AL_REVERB_MAX_GAIN },
		{ AL_REVERB_GAINHF,					Gain(Shape.TrebleLevel),		AL_REVERB_MIN_GAINHF,					AL_REVERB_MAX_GAINHF },
		{ AL_REVERB_DECAY_TIME,				Shape.Decay,					AL_REVERB_MIN_DECAY_TIME,				AL_REVERB_MAX_DECAY_TIME },
		{ AL_REVERB_DECAY_HFRATIO,			Shape.TrebleDecay,				AL_REVERB_MIN_DECAY_HFRATIO,			AL_REVERB_MAX_DECAY_HFRATIO },
		{ AL_REVERB_REFLECTIONS_GAIN,		Gain(Shape.Reflections),		AL_REVERB_MIN_REFLECTIONS_GAIN,			AL_REVERB_MAX_REFLECTIONS_GAIN },
		{ AL_REVERB_REFLECTIONS_DELAY,		Shape.ReflectionsDelay,			AL_REVERB_MIN_REFLECTIONS_DELAY,		AL_REVERB_MAX_REFLECTIONS_DELAY },
		{ AL_REVERB_LATE_REVERB_GAIN,		Gain(Shape.Echo),				AL_REVERB_MIN_LATE_REVERB_GAIN,			AL_REVERB_MAX_LATE_REVERB_GAIN },
		{ AL_REVERB_LATE_REVERB_DELAY,		Shape.EchoDelay,				AL_REVERB_MIN_LATE_REVERB_DELAY,		AL_REVERB_MAX_LATE_REVERB_DELAY },
	};
	for (const auto& Each : Values)
		Effectf(Place.Effect, Each.Name, std::min(std::max(Each.Value, Each.Lowest), Each.Highest));
	// The slot takes a copy.
	Sloti(Place.Slot, AL_EFFECTSLOT_EFFECT, Place.Effect);
}

void FRoomSound::Update(int Room, float Seconds)
{
	if (!DirectFilter)
		return;
	if (Room < 0 || Room >= ROOM_Max || !HasEcho(Room))
		Room = ROOM_NoReverb;
	if (Rooms[Current].Room != Room)
	{
		// Back through the door, or into a third room, which takes the place of the one that is quieter.
		const int Other = 1 - Current;
		if (Rooms[Other].Room != Room)
		{
			if (Rooms[Other].Loudness > 0.f)
				Slotf(Rooms[Other].Slot, AL_EFFECTSLOT_GAIN, Rooms[Other].Loudness = 0.f);
			if (HasEcho(Room))
				Furnish(Rooms[Other], Room);
			else
				Rooms[Other].Room = Room;
		}
		Current = Other;
	}
	const float Step = Seconds * 2.f;
	for (int i = 0; i < Places; ++i)
	{
		FPlace& Place = Rooms[i];
		const float Wanted = i == Current && HasEcho(Place.Room) ? 1.f : 0.f;
		const float Next = Place.Loudness < Wanted ? std::min(Wanted, Place.Loudness + Step) : std::max(Wanted, Place.Loudness - Step);
		if (Next != Place.Loudness)
			Slotf(Place.Slot, AL_EFFECTSLOT_GAIN, Place.Loudness = Next);
	}
}

void FRoomSound::Connect(ALuint Source) const
{
	if (!DirectFilter)
		return;
	for (int i = 0; i < Places; ++i)
		alSource3i(Source, AL_AUXILIARY_SEND_FILTER, Rooms[i].Slot, i, AL_FILTER_NULL);
}

float FRoomSound::Place(ALuint Source, float Attenuation) const
{
	if (!DirectFilter)
		return Attenuation;
	// On the Xbox the echo did not get quieter at all. Half as many decibels keep a far shot from being nothing but echo.
	const float Shared = std::sqrt(Attenuation);
	Filterf(DirectFilter, AL_LOWPASS_GAIN, Shared);
	alSourcei(Source, AL_DIRECT_FILTER, DirectFilter);
	return Shared;
}
