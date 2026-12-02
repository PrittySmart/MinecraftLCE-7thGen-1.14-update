#pragma once

#include "Tag.h"
#include "System.h"

class IntArrayTag : public Tag
{
#ifdef XSDK_PORT
	// Constructor arguments are borrowed. This owns decoded or copied data.
	unique_ptr<int[]> ownedData;
#endif
public:
	intArray data;

	IntArrayTag(const wstring &name) : Tag(name)
	{
	}

	IntArrayTag(const wstring &name, intArray data) : Tag(name)
	{
		this->data = data;
	}

	void write(DataOutput *dos)
	{
		dos->writeInt(data.length);
		for (unsigned int i = 0; i < data.length; i++)
		{
			dos->writeInt(data[i]);
		}
	}

	void load(DataInput *dis)
	{
		int length = dis->readInt();

#ifdef XSDK_PORT
		if (length < 0) throw DataFormatError();
		if (NbtReadLimits *limits = dis->nbtLimits()) limits->consumeArray(length, sizeof(int));
		ownedData.reset(length != 0 ? new int[length] : NULL);
		data = intArray(ownedData.get(), length);
#else
		if ( data.data ) delete[] data.data;
		data = intArray(length);
#endif
		for (int i = 0; i < length; i++)
		{
			data[i] = dis->readInt();
		}
	}

	byte getId() { return TAG_Int_Array; }

	wstring toString()
	{
		static wchar_t buf[32];
		swprintf(buf, 32, L"[%u ints]",data.length);
		return wstring( buf );
	}

	bool equals(Tag *obj)
	{
		if (Tag::equals(obj))
		{
			IntArrayTag *o = (IntArrayTag *) obj;
			return data.length == o->data.length && (data.length == 0 || memcmp(data.data, o->data.data, data.length * sizeof(int)) == 0);
		}
		return false;
	}

	Tag *copy()
	{
#ifdef XSDK_PORT
		unique_ptr<IntArrayTag> result(new IntArrayTag(getName()));
		if (data.length == 0) return result.release();
		result->ownedData.reset(new int[data.length]);
		result->data = intArray(result->ownedData.get(), data.length);
		System::arraycopy(data, 0, &result->data, 0, data.length);
		return result.release();
#else
		intArray cp = intArray(data.length);
		System::arraycopy(data, 0, &cp, 0, data.length);
		return new IntArrayTag(getName(), cp);
#endif
	}
};
