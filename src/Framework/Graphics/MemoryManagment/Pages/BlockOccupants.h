#pragma once
#include "Utilities.h"
#include <unordered_map>

namespace Graphics
{
struct BlockOccupants
{
	std::unordered_map<uint64_t, EntryKindEnum> kindByFirst; // Key = first byte of a placed resource
	std::unordered_map<uint64_t, EntryKindEnum> kindByLast; // Key = last byte of a placed resource

	void add(uint64_t firstByte_, uint64_t lastByte_, EntryKindEnum kind_)
	{
		this->kindByFirst.emplace(firstByte_, kind_);
		this->kindByLast.emplace(lastByte_, kind_);
	}

	void remove(uint64_t firstByte_, uint64_t lastByte_)
	{
		this->kindByFirst.erase(firstByte_);
		this->kindByLast.erase(lastByte_);
	}
};
}
