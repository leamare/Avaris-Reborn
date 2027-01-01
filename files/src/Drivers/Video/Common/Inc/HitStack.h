// What the draw calls of a frame belong to, for finding what lies under the mouse.
#pragma once

#include <stdint.h>
#include <utility>
#include <vector>

// Objects are pushed before they are drawn and popped afterwards, one inside the other.
class FHitStack
{
public:
	// Data is where the answer goes, Size the room there and later what was used. Without Data nothing is looked for.
	void Begin(BYTE* InData, INT* InSize)
	{
		Data = InData;
		Size = InSize;
		Hits.clear();
		Open.clear();
		Popped.clear();
	}

	bool IsActive() const { return Data != nullptr; }

	// The object that is drawn now, or -1.
	INT GetCurrent() const { return Open.empty() ? -1 : Open.back(); }

	void Push(const BYTE* Proxy, INT Count)
	{
		FHit Hit;
		if (!Open.empty())
			Hit.Data = Hits[Open.back()].Data;
		Hit.Start = Hit.Data.size();
		Hit.Outer = GetCurrent();
		Hit.Data.insert(Hit.Data.end(), Proxy, Proxy + Count);
		Open.push_back(INT(Hits.size()));
		Hits.push_back(std::move(Hit));
	}

	void Pop(INT Count, UBOOL Force)
	{
		check(!Open.empty());
		FHit& Hit = Hits[Open.back()];
		check(INT(Hit.Data.size() - Hit.Start) == Count);
		Hit.Forced = Force != 0;
		Popped.push_back(Open.back());
		Open.pop_back();
	}

	// The last object popped of those that can be seen counts, with all it is in. What others are in counts only where
	// none of them can be seen: the line of sight around a whole level has drawings of its own.
	void Finish(const std::vector<uint8_t>& Visible)
	{
		INT Count = 0;
		std::vector<uint8_t> Seen(Visible);
		Seen.resize(Hits.size());
		std::vector<uint8_t> Covered(Hits.size());
		for (INT Index = INT(Hits.size()) - 1; Index >= 0; --Index)
		{
			if (Hits[Index].Forced)
				Seen[Index] = 1;
			if ((Seen[Index] || Covered[Index]) && Hits[Index].Outer >= 0)
				Covered[Hits[Index].Outer] = 1;
		}
		for (INT Index = INT(Popped.size()) - 1; Index >= 0; --Index)
		{
			const FHit& Hit = Hits[Popped[Index]];
			if (!Seen[Popped[Index]] || Covered[Popped[Index]])
				continue;
			if (INT(Hit.Data.size()) <= *Size)
			{
				Count = INT(Hit.Data.size());
				appMemcpy(Data, Hit.Data.data(), Count);
			}
			break;
		}
		*Size = Count;
		Begin(nullptr, nullptr);
	}

private:
	struct FHit
	{
		std::vector<BYTE> Data;		// Of itself and all it is in.
		size_t Start = 0;			// Of its own part.
		INT Outer = -1;
		bool Forced = false;
	};
	std::vector<FHit> Hits;
	std::vector<INT> Open;
	std::vector<INT> Popped;
	BYTE* Data = nullptr;
	INT* Size = nullptr;
};
