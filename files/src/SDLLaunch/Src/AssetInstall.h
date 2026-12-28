// Puts the content of the original game next to the engine. Needs only SDL and zlib, so that it runs
// before the engine and on every platform.
#pragma once

#include <SDL3/SDL.h>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// A place that holds the content under the names of AssetList.inc.
class FAssetSource
{
public:
	struct FFile
	{
		std::string	Path;		// From the root of the content, with forward slashes.
		Uint64		Size;
	};
	typedef std::function<bool( const void* Data, size_t Size )> FWrite;

	virtual ~FAssetSource() {}
	// Passes the file on in pieces. False with Error set, or if Write returned false.
	virtual bool Read( const FFile& File, const FWrite& Write, std::string& Error ) = 0;

	std::vector<FFile>			Files;
	std::vector<std::string>	Extra;			// What this source needs besides AssetList.inc.
	std::string					Unfit;			// Read failed because the file cannot be converted: its path in Files as it is on the disc.
};

// Opens a directory, a zip archive or an image of the Xbox disc. The first two may hold the content one or more
// directories deeper, as that of the PC or as that of the disc.
std::unique_ptr<FAssetSource> OpenAssetSource( const std::string& Path, std::string& Error );

// Opens an image of the disc and takes the stream over. Without an error if it is something else.
std::unique_ptr<FAssetSource> OpenDiscImage( SDL_IOStream* Stream, std::string& Error );
// Gives the files of the disc the names and the form the game uses here.
std::unique_ptr<FAssetSource> OpenDiscFiles( std::unique_ptr<FAssetSource> Disc, std::string& Error );

struct FInstallProgress
{
	std::atomic<Uint64>	Done{0}, Total{0};		// Bytes.
	std::atomic<int>	File{-1};				// Of FAssetInstall::GetFiles.
	std::atomic<bool>	Cancel{false};
};

// Copies the content into Root, the directory above System.
class FAssetInstall
{
public:
	explicit FAssetInstall( const std::string& InRoot ) : Root( InRoot ) {}

	bool IsInstalled() const;
	// Nothing of the list is missing, except for languages.
	bool IsComplete() const;
	// An installation that was started, but not finished.
	bool IsInterrupted() const;
	// Compares the source with the list of files. Nothing is written if this fails, which it does only if the source
	// has not even what the game needs to start.
	bool Prepare( FAssetSource& Source, std::string& Error );
	bool Run( FAssetSource& Source, FInstallProgress& Progress, std::string& Error );

	struct FJob
	{
		std::string					Path;
		const FAssetSource::FFile*	File;
	};
	const std::vector<FJob>& GetFiles() const { return Jobs; }
	// What the source does not have, or has in a form that cannot be converted. The latter is copied under its own name.
	const std::vector<std::string>& GetSkipped() const { return Skipped; }
	// "3 files are missing: ...", or nothing.
	std::string DescribeSkipped() const;

private:
	bool CopyOne( FAssetSource& Source, const FJob& Job, FInstallProgress& Progress, std::string& Error );

	std::string					Root;
	std::vector<FJob>			Jobs;
	std::vector<std::string>	Skipped;
};

// The files an installation consists of.
const std::vector<std::string>& GetAssetList();
