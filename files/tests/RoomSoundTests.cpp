// A click in rooms of different kinds, mixed into memory.
#include "ALRoom.h"

#include <AL/alext.h>
#include <cmath>
#include <cstdio>
#include <vector>

static const int Rate = 48000;
static int Failures;

static void Check(const char* What, bool Passed, double Value)
{
	if (Passed)
		return;
	++Failures;
	std::fprintf(stderr, "FAIL: %s (%g)\n", What, Value);
}

static LPALCRENDERSAMPLESSOFT Render;

// How loud the next moments are on both sides together.
static double Listen(ALCdevice* Device, double Seconds)
{
	std::vector<float> Samples(size_t(Rate * Seconds) * 2);
	Render(Device, Samples.data(), ALCsizei(Samples.size() / 2));
	double Sum = 0.0;
	for (const float Sample : Samples)
		Sum += double(Sample) * Sample;
	return std::sqrt(Sum / double(Samples.size()));
}

int main()
{
	const auto Open = reinterpret_cast<LPALCLOOPBACKOPENDEVICESOFT>(alcGetProcAddress(nullptr, "alcLoopbackOpenDeviceSOFT"));
	Render = reinterpret_cast<LPALCRENDERSAMPLESSOFT>(alcGetProcAddress(nullptr, "alcRenderSamplesSOFT"));
	ALCdevice* const Device = Open && Render ? Open(nullptr) : nullptr;
	if (!Device)
	{
		std::fprintf(stderr, "SKIP: this OpenAL cannot mix into memory\n");
		return 77;
	}
	const ALCint Attributes[] = { ALC_FORMAT_CHANNELS_SOFT, ALC_STEREO_SOFT, ALC_FORMAT_TYPE_SOFT, ALC_FLOAT_SOFT, ALC_FREQUENCY, Rate,
		ALC_OUTPUT_LIMITER_SOFT, ALC_FALSE, ALC_HRTF_SOFT, ALC_FALSE, 0 };
	ALCcontext* const Context = alcCreateContext(Device, Attributes);
	alcMakeContextCurrent(Context);
	alDistanceModel(AL_NONE);

	FRoomSound Room;
	if (!Room.Init(Device))
	{
		std::fprintf(stderr, "SKIP: this OpenAL has no effects\n");
		return 77;
	}
	std::vector<ALshort> Noise(Rate / 50);
	unsigned Random = 1;
	for (ALshort& Sample : Noise)
		Sample = ALshort((Random = Random * 1103515245u + 12345u) >> 16);
	ALuint Buffer = 0, Source = 0;
	alGenBuffers(1, &Buffer);
	alBufferData(Buffer, AL_FORMAT_MONO16, Noise.data(), ALsizei(Noise.size() * sizeof(ALshort)), Rate);
	alGenSources(1, &Source);
	alSourcei(Source, AL_BUFFER, Buffer);
	Room.Connect(Source);

	struct FResult { double Sound, Echo; };
	const auto Click = [&](int Kind, float Attenuation) -> FResult
	{
		for (int i = 0; i < 20; ++i)
		{
			Room.Update(Kind, 0.05f);
			Listen(Device, 0.05);
		}
		// What is left of the room before has to fade.
		Listen(Device, 12.0);
		alSourcef(Source, AL_GAIN, Room.Place(Source, Attenuation));
		alSourcePlay(Source);
		const double Sound = Listen(Device, 0.03);
		Listen(Device, 0.2);
		return { Sound, Listen(Device, 0.5) };
	};

	const FResult None = Click(ROOM_NoReverb, 1.f), Default = Click(ROOM_Default, 1.f);
	Check("a sound is heard", None.Sound > 0.05, None.Sound);
	Check("without an echo nothing is left of it", None.Echo < 1e-5, None.Echo);
	Check("most maps do not ask for an echo", Default.Echo < 1e-5, Default.Echo);
	const FResult Hangar = Click(ROOM_Hangar, 1.f), Padded = Click(ROOM_PaddedCell, 1.f), Hallway = Click(ROOM_Hallway, 1.f);
	Check("a hangar has a long echo", Hangar.Echo > 1e-3, Hangar.Echo);
	Check("so has a hallway", Hallway.Echo > 1e-3, Hallway.Echo);
	Check("the echo is quieter than the sound", Hangar.Echo < Hangar.Sound / 2, Hangar.Echo / Hangar.Sound);
	Check("a padded cell swallows it", Padded.Echo < Hangar.Echo / 20, Padded.Echo);
	const FResult Far = Click(ROOM_Hangar, 0.01f);
	Check("a far sound is quieter by half as many decibels in its echo", std::fabs(Far.Echo / Hangar.Echo - 0.1) < 0.02, Far.Echo / Hangar.Echo);
	const FResult FarNone = Click(ROOM_NoReverb, 0.01f);
	Check("the sound itself by all of them", std::fabs(FarNone.Sound / None.Sound - 0.01) < 0.002, FarNone.Sound / None.Sound);
	Check("a place that does not exist has no echo", Click(99, 1.f).Echo < 1e-5, 0.0);
	Check("no errors", alGetError() == AL_NO_ERROR, 0.0);

	// Through a door and back again, and through a third room in between: no more than two sound at once.
	for (const int Kind : { ROOM_Cave, ROOM_Hallway, ROOM_Cave, ROOM_City, ROOM_Hallway, ROOM_NoReverb, ROOM_Cave })
		for (int i = 0; i < 3; ++i)
		{
			Room.Update(Kind, 0.05f);
			Listen(Device, 0.05);
		}
	Check("the last room is the one that is heard", Click(ROOM_Cave, 1.f).Echo > 1e-3, 0.0);
	Check("still no errors", alGetError() == AL_NO_ERROR, 0.0);

	alDeleteSources(1, &Source);
	alDeleteBuffers(1, &Buffer);
	Room.Destroy();
	Check("everything can be deleted", alGetError() == AL_NO_ERROR, 0.0);
	alcMakeContextCurrent(nullptr);
	alcDestroyContext(Context);
	alcCloseDevice(Device);
	if (!Failures)
		std::puts("RoomSoundTests: the rooms sound as they should");
	return Failures ? 1 : 0;
}
