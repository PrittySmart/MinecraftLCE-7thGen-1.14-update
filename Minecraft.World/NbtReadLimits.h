#pragma once

#include <stddef.h>

struct DataFormatError {};

class NbtReadLimits
{
public:
	void consume(size_t bytes)
	{
		if (bytes > remaining) throw DataFormatError();
		remaining -= bytes;
	}

	class TagScope
	{
	public:
		explicit TagScope(NbtReadLimits *limits) : limits(limits)
		{
			if (limits == NULL) return;
			if (limits->depth >= MaxDepth) throw DataFormatError();
			limits->consume(TagCost);
			++limits->depth;
		}
		~TagScope() { if (limits != NULL) --limits->depth; }
		TagScope(const TagScope &) = delete;
		TagScope &operator=(const TagScope &) = delete;
	private:
		NbtReadLimits *limits;
	};
	void consumeArray(int length, size_t elementSize)
	{
		if (length < 0 || static_cast<size_t>(length) > remaining / elementSize) throw DataFormatError();
		consume(static_cast<size_t>(length) * elementSize);
	}

private:
	static constexpr unsigned int MaxDepth = 64;
	// Charge for each tag and its container bookkeeping as well as array and string payloads.
	static constexpr size_t TagCost = 128;
	size_t remaining = 16 * 1024 * 1024;
	unsigned int depth = 0;
};
