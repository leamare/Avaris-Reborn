#include "FFmpegLoader.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace
{
	void* OpenCodecLibrary(const char* Name, int Major)
	{
#if defined(_WIN32)
		const std::string Filename = std::string(Name) + "-" + std::to_string(Major) + ".dll";
		return reinterpret_cast<void*>(LoadLibraryA(Filename.c_str()));
#else
		const std::string Filename = std::string("lib") + Name + ".so." + std::to_string(Major);
		return dlopen(Filename.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
	}

	template<typename T>
	bool LoadSymbol(void* Library, const char* Name, T& Target, std::string& Error)
	{
#if defined(_WIN32)
		Target = reinterpret_cast<T>(GetProcAddress(reinterpret_cast<HMODULE>(Library), Name));
#else
		Target = reinterpret_cast<T>(dlsym(Library, Name));
#endif
		if (!Target)
		{
			Error = Name;
			return false;
		}
		return true;
	}
}

void FFMpegLibraries::Load()
{
	void* Format = OpenCodecLibrary("avformat", LIBAVFORMAT_VERSION_MAJOR);
	void* Codec = OpenCodecLibrary("avcodec", LIBAVCODEC_VERSION_MAJOR);
	void* Scale = OpenCodecLibrary("swscale", LIBSWSCALE_VERSION_MAJOR);
	void* Util = OpenCodecLibrary("avutil", LIBAVUTIL_VERSION_MAJOR);
	if (!Format || !Codec || !Scale || !Util)
	{
		Error = "Unable to load the FFmpeg shared libraries";
		return;
	}
#define LOAD_AVFORMAT(Name) if (!LoadSymbol(Format, #Name, Name, Error)) return
#define LOAD_AVCODEC(Name) if (!LoadSymbol(Codec, #Name, Name, Error)) return
#define LOAD_AVUTIL(Name) if (!LoadSymbol(Util, #Name, Name, Error)) return
#define LOAD_SWSCALE(Name) if (!LoadSymbol(Scale, #Name, Name, Error)) return
	LOAD_AVFORMAT(avformat_alloc_context);
	LOAD_AVFORMAT(avformat_open_input);
	LOAD_AVFORMAT(avformat_find_stream_info);
	LOAD_AVFORMAT(avformat_close_input);
	LOAD_AVFORMAT(av_find_best_stream);
	LOAD_AVFORMAT(avio_alloc_context);
	LOAD_AVFORMAT(avio_context_free);
	LOAD_AVCODEC(avcodec_find_decoder);
	LOAD_AVCODEC(avcodec_alloc_context3);
	LOAD_AVCODEC(avcodec_parameters_to_context);
	LOAD_AVCODEC(avcodec_open2);
	LOAD_AVCODEC(avcodec_free_context);
	LOAD_AVCODEC(avcodec_send_packet);
	LOAD_AVCODEC(avcodec_receive_frame);
	LOAD_AVCODEC(avcodec_flush_buffers);
	LOAD_AVUTIL(av_frame_alloc);
	LOAD_AVUTIL(av_frame_free);
	LOAD_AVUTIL(av_frame_unref);
	LOAD_AVCODEC(av_packet_alloc);
	LOAD_AVCODEC(av_packet_free);
	LOAD_AVCODEC(av_packet_unref);
	LOAD_AVFORMAT(av_read_frame);
	LOAD_AVFORMAT(av_seek_frame);
	LOAD_AVUTIL(av_malloc);
	LOAD_AVUTIL(av_free);
	LOAD_AVUTIL(av_strerror);
	LOAD_SWSCALE(sws_getContext);
	LOAD_SWSCALE(sws_freeContext);
	LOAD_SWSCALE(sws_scale);
#undef LOAD_AVFORMAT
#undef LOAD_AVCODEC
#undef LOAD_AVUTIL
#undef LOAD_SWSCALE
	Ready = true;
}

FFMpegLibraries& FFmpegLibrary()
{
	static FFMpegLibraries Libraries;
	static std::once_flag Once;
	std::call_once(Once, [] { Libraries.Load(); });
	return Libraries;
}
