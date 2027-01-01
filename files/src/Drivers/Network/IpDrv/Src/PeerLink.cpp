// Peers over libdatachannel.
#include "PeerLink.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <rtc/rtc.hpp>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <mbedtls/x509_crt.h>

#include "PeerProtocol.h"

static const size_t MaxWaiting = 256, MaxPacketSize = 2048, MaxUnsent = 16384;
// What is known by then has to do.
static const std::chrono::seconds GatheringTime(3);

static bool GLibraryUsed = false;

// =====================================================================================================================
//  Identity
// =====================================================================================================================

static std::string ToHex(const unsigned char* Bytes, size_t Count)
{
	std::string Text;
	for (size_t Index = 0; Index < Count; ++Index)
	{
		Text += "0123456789abcdef"[Bytes[Index] >> 4];
		Text += "0123456789abcdef"[Bytes[Index] & 15];
	}
	return Text;
}

// Empty if the two do not belong together.
static std::string FindId(const std::string& Certificate, const std::string& Key)
{
	std::string Id;
	mbedtls_x509_crt Parsed;
	mbedtls_pk_context Secret;
	mbedtls_entropy_context Entropy;
	mbedtls_ctr_drbg_context Random;
	mbedtls_x509_crt_init(&Parsed);
	mbedtls_pk_init(&Secret);
	mbedtls_entropy_init(&Entropy);
	mbedtls_ctr_drbg_init(&Random);
	unsigned char Hash[32];
	if (!mbedtls_ctr_drbg_seed(&Random, mbedtls_entropy_func, &Entropy, nullptr, 0)
		&& !mbedtls_x509_crt_parse(&Parsed, (const unsigned char*)Certificate.c_str(), Certificate.size() + 1)
		&& !mbedtls_pk_parse_key(&Secret, (const unsigned char*)Key.c_str(), Key.size() + 1, nullptr, 0, mbedtls_ctr_drbg_random, &Random)
		&& !mbedtls_pk_check_pair(&Parsed.pk, &Secret, mbedtls_ctr_drbg_random, &Random)
		&& !mbedtls_sha256(Parsed.raw.p, Parsed.raw.len, Hash, 0))
		Id = ToHex(Hash, PeerProtocol::IdLength / 2);
	mbedtls_ctr_drbg_free(&Random);
	mbedtls_entropy_free(&Entropy);
	mbedtls_pk_free(&Secret);
	mbedtls_x509_crt_free(&Parsed);
	return Id;
}

bool FPeerIdentity::Make()
{
	*this = FPeerIdentity();
	mbedtls_pk_context Secret;
	mbedtls_x509write_cert Writer;
	mbedtls_entropy_context Entropy;
	mbedtls_ctr_drbg_context Random;
	mbedtls_pk_init(&Secret);
	mbedtls_x509write_crt_init(&Writer);
	mbedtls_entropy_init(&Entropy);
	mbedtls_ctr_drbg_init(&Random);
	unsigned char Serial[16], Text[4096];
	bool bMade = !mbedtls_ctr_drbg_seed(&Random, mbedtls_entropy_func, &Entropy, nullptr, 0)
		&& !mbedtls_ctr_drbg_random(&Random, Serial, sizeof(Serial))
		&& !mbedtls_pk_setup(&Secret, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))
		&& !mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(Secret), mbedtls_ctr_drbg_random, &Random);
	if (bMade)
	{
		Serial[0] = (Serial[0] & 0x7f) | 1;
		mbedtls_x509write_crt_set_subject_key(&Writer, &Secret);
		mbedtls_x509write_crt_set_issuer_key(&Writer, &Secret);
		mbedtls_x509write_crt_set_md_alg(&Writer, MBEDTLS_MD_SHA256);
		// Both sides compare the fingerprint only. The clock of a computer can be wrong.
		bMade = !mbedtls_x509write_crt_set_subject_name(&Writer, "CN=game") && !mbedtls_x509write_crt_set_issuer_name(&Writer, "CN=game")
			&& !mbedtls_x509write_crt_set_validity(&Writer, "20200101000000", "20991231235959")
			&& !mbedtls_x509write_crt_set_serial_raw(&Writer, Serial, sizeof(Serial))
			&& !mbedtls_x509write_crt_pem(&Writer, Text, sizeof(Text), mbedtls_ctr_drbg_random, &Random);
		if (bMade)
			Certificate = (const char*)Text;
		bMade = bMade && !mbedtls_pk_write_key_pem(&Secret, Text, sizeof(Text));
		if (bMade)
			Key = (const char*)Text;
		memset(Text, 0, sizeof(Text));
	}
	mbedtls_ctr_drbg_free(&Random);
	mbedtls_entropy_free(&Entropy);
	mbedtls_x509write_crt_free(&Writer);
	mbedtls_pk_free(&Secret);
	if (bMade)
		Id = FindId(Certificate, Key);
	return IsValid();
}

bool FPeerIdentity::Load(const std::string& Path)
{
	std::string Text;
	if (FILE* const File = fopen(Path.c_str(), "rb"))
	{
		char Bytes[8192];
		Text.assign(Bytes, fread(Bytes, 1, sizeof(Bytes), File));
		fclose(File);
	}
	const size_t Start = Text.find("-----BEGIN CERTIFICATE-----");
	if (Start != std::string::npos)
	{
		Key = Text.substr(0, Start);
		Certificate = Text.substr(Start);
		Id = FindId(Certificate, Key);
		if (IsValid())
			return true;
	}
	if (!Make())
		return false;

	// Nobody else may read the key.
#ifdef _WIN32
	FILE* const File = fopen(Path.c_str(), "wb");
#else
	const int Handle = open(Path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	if (Handle >= 0)
		fchmod(Handle, 0600);
	FILE* const File = Handle >= 0 ? fdopen(Handle, "wb") : nullptr;
#endif
	if (File)
	{
		const std::string Both = Key + Certificate;
		fwrite(Both.data(), 1, Both.size(), File);
		fclose(File);
	}
	return true;
}

// =====================================================================================================================
//  Peers
// =====================================================================================================================

// Outlives the peer until the last call of the library has returned.
struct FPeer::FShared
{
	std::mutex								Lock;
	EState									State = Connecting;
	std::deque<std::vector<unsigned char>>	Waiting;
	bool									bComplete = false;

	void Close()
	{
		const std::lock_guard<std::mutex> Guard(Lock);
		State = Closed;
	}
};

struct FPeer::FLibrary
{
	std::shared_ptr<rtc::PeerConnection>	Connection;
	std::shared_ptr<rtc::DataChannel>		Channel;
	std::chrono::steady_clock::time_point	Started;
	bool									bStarted = false, bTaken = false;
};

FPeer::FPeer(const FPeerServers& Servers, const FPeerIdentity* Identity)
:	Shared(std::make_shared<FShared>())
,	Library(std::make_unique<FLibrary>())
{
	try
	{
		GLibraryUsed = true;
		rtc::InitLogger(rtc::LogLevel::None);
		rtc::Configuration Settings;
		Settings.disableAutoNegotiation = true;
		Settings.maxMessageSize = 65536;
		if (!Servers.Host.empty())
		{
			Settings.iceServers.emplace_back(Servers.Host, (uint16_t)Servers.Port);
			if (!Servers.User.empty())
				Settings.iceServers.emplace_back(Servers.Host, (uint16_t)Servers.Port, Servers.User, Servers.Password);
		}
		if (Servers.bOnlyRelay)
			Settings.iceTransportPolicy = rtc::TransportPolicy::Relay;
		if (Identity)
		{
			Settings.certificatePemFile = Identity->Certificate;
			Settings.keyPemFile = Identity->Key;
		}
		Library->Connection = std::make_shared<rtc::PeerConnection>(Settings);
		const std::shared_ptr<FShared> Mine = Shared;
		Library->Connection->onStateChange([Mine](rtc::PeerConnection::State State)
		{
			if (State == rtc::PeerConnection::State::Failed || State == rtc::PeerConnection::State::Closed)
				Mine->Close();
		});
		Library->Connection->onGatheringStateChange([Mine](rtc::PeerConnection::GatheringState State)
		{
			const std::lock_guard<std::mutex> Guard(Mine->Lock);
			Mine->bComplete |= State == rtc::PeerConnection::GatheringState::Complete;
		});

		// Both sides know the channel. The game sorts its packets and sends again what it needs.
		rtc::DataChannelInit Kind;
		Kind.negotiated = true;
		Kind.id = 0;
		Kind.reliability.unordered = true;
		Kind.reliability.maxRetransmits = 0;
		Library->Channel = Library->Connection->createDataChannel("", Kind);
		Library->Channel->onOpen([Mine]()
		{
			const std::lock_guard<std::mutex> Guard(Mine->Lock);
			if (Mine->State == Connecting)
				Mine->State = Open;
		});
		Library->Channel->onClosed([Mine]() { Mine->Close(); });
		Library->Channel->onMessage([Mine](rtc::message_variant Message)
		{
			const rtc::binary* const Bytes = std::get_if<rtc::binary>(&Message);
			if (!Bytes || Bytes->empty() || Bytes->size() > MaxPacketSize)
				return;
			const unsigned char* const First = (const unsigned char*)Bytes->data();
			const std::lock_guard<std::mutex> Guard(Mine->Lock);
			if (Mine->Waiting.size() < MaxWaiting)
				Mine->Waiting.emplace_back(First, First + Bytes->size());
		});
	}
	catch (const std::exception&)
	{
		Shared->Close();
	}
}

FPeer::~FPeer()
{
	try
	{
		if (Library->Channel)
			Library->Channel->resetCallbacks();
		if (Library->Connection)
		{
			Library->Connection->resetCallbacks();
			Library->Connection->close();
		}
	}
	catch (const std::exception&) {}
}

bool FPeer::Offer()
{
	try
	{
		Library->Connection->setLocalDescription(rtc::Description::Type::Offer);
		Library->Started = std::chrono::steady_clock::now();
		return Library->bStarted = true;
	}
	catch (const std::exception&)
	{
		Shared->Close();
		return false;
	}
}

bool FPeer::Answer(const std::string& Description)
{
	try
	{
		Library->Connection->setRemoteDescription(rtc::Description(Description, rtc::Description::Type::Offer));
		Library->Connection->setLocalDescription(rtc::Description::Type::Answer);
		Library->Started = std::chrono::steady_clock::now();
		return Library->bStarted = true;
	}
	catch (const std::exception&)
	{
		Shared->Close();
		return false;
	}
}

bool FPeer::Accept(const std::string& Description, const std::string& Id)
{
	try
	{
		const rtc::Description Remote(Description, rtc::Description::Type::Answer);
		const auto Fingerprint = Remote.fingerprint();
		if (!Fingerprint || Fingerprint->algorithm != rtc::CertificateFingerprint::Algorithm::Sha256)
			return false;
		std::string Digits;
		for (const char Letter : Fingerprint->value)
			if (Letter != ':')
				Digits += (char)tolower((unsigned char)Letter);
		if (Digits.size() != 64 || Digits.compare(0, Id.size(), Id))
			return false;
		Library->Connection->setRemoteDescription(Remote);
		return true;
	}
	catch (const std::exception&)
	{
		Shared->Close();
		return false;
	}
}

bool FPeer::TakeDescription(std::string& Description)
{
	if (!Library->bStarted || Library->bTaken)
		return false;
	{
		const std::lock_guard<std::mutex> Guard(Shared->Lock);
		if (!Shared->bComplete && std::chrono::steady_clock::now() - Library->Started < GatheringTime)
			return false;
	}
	try
	{
		const auto Local = Library->Connection->localDescription();
		if (!Local)
			return false;
		Description = std::string(*Local);
		return Library->bTaken = true;
	}
	catch (const std::exception&)
	{
		Shared->Close();
		return false;
	}
}

FPeer::EState FPeer::GetState() const
{
	const std::lock_guard<std::mutex> Guard(Shared->Lock);
	return Shared->State;
}

void FPeer::Send(const void* Data, size_t Count)
{
	if (GetState() != Open)
		return;
	try
	{
		// Late packets are of no use. The game sends new ones.
		if (Library->Channel->bufferedAmount() <= MaxUnsent)
			Library->Channel->send((const rtc::byte*)Data, Count);
	}
	catch (const std::exception&)
	{
		Shared->Close();
	}
}

bool FPeer::Receive(std::vector<unsigned char>& Packet)
{
	const std::lock_guard<std::mutex> Guard(Shared->Lock);
	if (Shared->Waiting.empty())
		return false;
	Packet.swap(Shared->Waiting.front());
	Shared->Waiting.pop_front();
	return true;
}

void ClosePeerLibrary()
{
	if (!GLibraryUsed)
		return;
	GLibraryUsed = false;
	try
	{
		rtc::Cleanup().wait_for(std::chrono::seconds(3));
	}
	catch (const std::exception&) {}
}
