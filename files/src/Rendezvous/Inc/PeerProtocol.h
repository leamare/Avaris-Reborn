// What a game and the rendezvous server say to each other over TCP.
//
// A message is a line with a verb, what it is about ("-" for nothing) and the number of bytes of the text that follows.
//
//	HOST id			A game that players can join. The text describes it, one "key=value" in each line.
//	STATE -			The same for a change of it.
//	GUEST id		A player who wants to join this game.
//	WELCOME ip		The answer to HOST and GUEST: how the other side sees them. The text has the servers for ICE.
//	OFFER id		From a guest: its session description. The host gets it with "number/ip" in place of the id.
//	ANSWER number	The description of the host, for the offer with this number. The guest gets it with "-".
//	REFUSE number	The host does not want this guest. The text tells why.
//	ERROR word		The server ends the connection. The words are in EPeerError. The text is for people.
//	LIST -			All games. The server sends one LIST with a game in each line, its fields between tabs, and closes.
//	PING, PONG -	Shows that the other one is still there.
#pragma once

#include <cstdlib>
#include <cstring>
#include <string>

namespace PeerProtocol
{
	enum
	{
		DefaultPort		= 7790,
		IdLength		= 32,		// Hexadecimal digits: the first half of the SHA-256 fingerprint of the host's certificate.
		MaxLine			= 128,
		MaxText			= 8192,
		PingSeconds		= 15,
		SilentSeconds	= 45		// Then the other side is gone.
	};

	struct FMessage
	{
		std::string Verb, About, Text;
	};

	inline std::string Pack(const char* Verb, const std::string& About = "-", const std::string& Text = std::string())
	{
		return std::string(Verb) + ' ' + (About.empty() ? std::string("-") : About) + ' ' + std::to_string(Text.size()) + '\n' + Text;
	}

	// Puts what arrives in pieces together.
	class FInbox
	{
	public:
		void Add(const char* Bytes, size_t Count)	{ Data.append(Bytes, Count); }
		bool IsBroken() const						{ return bBroken; }

		bool Take(FMessage& Message)
		{
			if (bBroken)
				return false;
			const size_t End = Data.find('\n');
			if (End == std::string::npos || End > MaxLine)
			{
				bBroken = Data.size() > MaxLine;
				return false;
			}
			const std::string Line = Data.substr(0, End);
			const size_t First = Line.find(' '), Second = First == std::string::npos ? First : Line.find(' ', First + 1);
			if (Second == std::string::npos || Second + 1 == Line.size() || Line.find_first_not_of("0123456789", Second + 1) != std::string::npos || Line.size() - Second > 6)
			{
				bBroken = true;
				return false;
			}
			const size_t Size = (size_t)atoi(Line.c_str() + Second + 1);
			if (Size > MaxLength)
			{
				bBroken = true;
				return false;
			}
			if (Data.size() < End + 1 + Size)
				return false;
			Message.Verb = Line.substr(0, First);
			Message.About = Line.substr(First + 1, Second - First - 1);
			Message.Text = Data.substr(End + 1, Size);
			Data.erase(0, End + 1 + Size);
			return true;
		}

		size_t	MaxLength = MaxText;

	private:
		std::string	Data;
		bool		bBroken = false;
	};

	inline bool IsId(const std::string& Text)
	{
		return Text.size() == IdLength && Text.find_first_not_of("0123456789abcdef") == std::string::npos;
	}

	// The value of a "key=value" line, or nothing.
	inline std::string GetValue(const std::string& Text, const char* Key)
	{
		const size_t Length = strlen(Key);
		for (size_t Start = 0; Start < Text.size(); )
		{
			size_t End = Text.find('\n', Start);
			if (End == std::string::npos)
				End = Text.size();
			if (End - Start > Length && Text[Start + Length] == '=' && !Text.compare(Start, Length, Key))
				return Text.substr(Start + Length + 1, End - Start - Length - 1);
			Start = End + 1;
		}
		return std::string();
	}

	// Of a game, in the order in which a line of the list has them after the id.
	static const char* const Fields[] = { "name", "map", "game", "players", "max", "flags", "version", "mutators" };
}
