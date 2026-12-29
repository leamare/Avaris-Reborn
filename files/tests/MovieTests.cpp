#include "FFmpegMoviePlayer.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static bool Check(bool Condition, const char* Message)
{
	if (!Condition)
		fprintf(stderr, "MovieTests: %s\n", Message);
	return Condition;
}

static std::vector<uint8_t> Frame(const FFMpegMoviePlayer& Player)
{
	const uint8_t* Data = static_cast<const uint8_t*>(Player.GetFrameData());
	return Data ? std::vector<uint8_t>(Data, Data + Player.GetWidth() * Player.GetHeight() * 4) : std::vector<uint8_t>();
}

static bool CheckStagedMoviePaths(const char* Fixture)
{
	namespace fs = std::filesystem;
	const fs::path Original = fs::current_path();
	const fs::path Workspace = fs::absolute(Fixture).string() + ".paths";
	if (!Check(fs::create_directory(Workspace), "movie path fixture directory already exists"))
		return false;
	const fs::path Runtime = Workspace / "runtime";
	const fs::path Assets = Workspace / "assets";
	const fs::path Movie = Assets / "Textures/Movies/Fixture.avi";
	const fs::path External = Workspace / "assets-other/External.avi";
	fs::create_directories(Runtime / "System");
	fs::create_directories(Runtime / "Textures/Movies");
	fs::create_directories(Movie.parent_path());
	fs::create_directories(External.parent_path());
	fs::copy_file(Fixture, Movie);
	fs::copy_file(Fixture, External);
	fs::copy_file(Fixture, Runtime / "System/Local.avi");
	fs::create_symlink(Movie, Runtime / "Textures/Movies/Fixture.avi");
	fs::create_symlink(External, Runtime / "Textures/Movies/External.avi");
	fs::create_symlink(Movie, Runtime / "Textures/Movies/WrongName.avi");
	fs::current_path(Runtime / "System");
	unsetenv("AVARIS_ASSETS_DIR");
	const std::string Unapproved = ResolveMoviePath("D:\\Textures\\Movies\\Fixture.avi");
	const bool NoRoot = Unapproved.empty();
	setenv("AVARIS_ASSETS_DIR", Assets.c_str(), 1);
	const std::string Staged = ResolveMoviePath("D:\\Textures\\Movies\\Fixture.avi");
	const bool Safe = ResolveMoviePath("D:\\Textures\\Movies\\External.avi").empty() &&
		ResolveMoviePath("D:\\Textures\\Movies\\WrongName.avi").empty() && ResolveMoviePath(External.string()).empty();
	const bool AnyCase = !Staged.empty() && ResolveMoviePath("d:\\textures\\MOVIES\\fixture.avi") == Staged;
	const bool Local = ResolveMoviePath("Local.avi") == (Runtime / "System/Local.avi").string();
	const bool Reopen = ResolveMoviePath(Movie.string()) == Movie.string();
	bool Decoded = false;
	{
		FFMpegMoviePlayer Player;
		bool Finished = false;
		Decoded = Staged == Movie.string() && Player.OpenFile(Staged.c_str(), false) && Player.AdvanceFrame(0.f, false, Finished);
	}
	unsetenv("AVARIS_ASSETS_DIR");
	fs::current_path(Original);
	fs::remove_all(Workspace);
	if (!NoRoot || !Safe || !Decoded || !Reopen)
		std::fprintf(stderr, "MovieTests: unapproved=%s staged=%s expected=%s\n", Unapproved.c_str(), Staged.c_str(), Movie.c_str());
	return Check(NoRoot, "an unapproved external movie was accepted") &
		Check(Safe, "an unrelated or mismatched movie path was accepted") &
		Check(Local, "movie resolution lost local playback") &
		Check(AnyCase, "a folder in another case was not found") &
		Check(Decoded && Reopen, "launcher-staged movie could not be resolved, decoded or reopened");
}

int main(int argc, char** argv)
{
	if (!Check(argc == 2, "expected a generated video path") || !CheckStagedMoviePaths(argv[1]))
		return 1;
	bool Finished = false;
	FFMpegMoviePlayer File;
	if (!Check(File.OpenFile(argv[1], false), File.GetError()) ||
		!Check(File.AdvanceFrame(0.f, false, Finished), "unable to decode the first file frame") ||
		!Check(File.GetWidth() == 64 && File.GetHeight() == 48, "wrong video dimensions") ||
		!Check(!Finished && File.HasFrame(), "first file frame is not ready"))
		return 1;
	const std::vector<uint8_t> First = Frame(File);
	if (!Check(File.AdvanceFrame(0.25f, false, Finished), "unable to decode the second file frame"))
		return 1;
	const std::vector<uint8_t> Second = Frame(File);
	if (!Check(First != Second, "file decoding returned a static placeholder") ||
		!Check(File.AdvanceFrame(10.f, false, Finished) && !Finished && File.HasFrame(), "the final frame was discarded at EOF") ||
		!Check(!File.AdvanceFrame(11.f, false, Finished) && Finished && !File.HasFrame(), "EOF did not finish the movie after its final frame") ||
		!Check(!File.AdvanceFrame(12.f, false, Finished) && !Finished, "EOF completion was reported more than once") ||
		!Check(File.Reset(), "file reset failed") ||
		!Check(File.AdvanceFrame(0.f, false, Finished) && Frame(File) == First, "reset did not restore the first frame"))
		return 1;

	std::ifstream Input(argv[1], std::ios::binary);
	const std::vector<uint8_t> Bytes((std::istreambuf_iterator<char>(Input)), std::istreambuf_iterator<char>());
	FFMpegMoviePlayer Memory;
	if (!Check(!Bytes.empty(), "unable to read the generated fixture") ||
		!Check(Memory.OpenMemory(Bytes.data(), Bytes.size(), false), Memory.GetError()) ||
		!Check(Memory.AdvanceFrame(0.f, false, Finished) && Frame(Memory) == First, "memory decoding differs from file decoding"))
		return 1;
	FFMpegMoviePlayer Loop;
	if (!Check(Loop.OpenMemory(Bytes.data(), Bytes.size(), true), Loop.GetError()) ||
		!Check(Loop.AdvanceFrame(0.f, false, Finished), "unable to start looping movie") ||
		!Check(Loop.AdvanceFrame(0.25f, false, Finished), "unable to advance looping movie") ||
		!Check(Loop.AdvanceFrame(0.5f, false, Finished) && !Finished && Loop.HasFrame(), "looping movie did not restart"))
		return 1;
	FFMpegMoviePlayer Manual;
	if (!Check(Manual.OpenFile(argv[1], false), Manual.GetError()))
		return 1;
	for (int Index = 0; Index < 5; ++Index)
	{
		const int PreviousRevision = Manual.GetRevision();
		if (!Check(Manual.AdvanceFrame(static_cast<float>(Index), true, Finished) && Manual.HasFrame() && !Finished,
			"manual-framerate mode skipped or completed a frame") ||
			!Check(Manual.GetRevision() != PreviousRevision, "manual-framerate mode did not advance exactly once"))
			return 1;
	}
	if (!Check(!Manual.AdvanceFrame(5.f, true, Finished) && Finished && !Manual.HasFrame(), "manual-framerate EOF was not reported after the final frame"))
		return 1;
	const uint8_t Invalid[] = {0, 1, 2, 3, 4, 5, 6, 7};
	FFMpegMoviePlayer InvalidMovie;
	if (!Check(!InvalidMovie.OpenMemory(Invalid, sizeof(Invalid), false), "invalid movie data was accepted"))
		return 1;
	printf("MovieTests: file, memory, EOF, looping, and reset checks passed\n");
	return 0;
}
