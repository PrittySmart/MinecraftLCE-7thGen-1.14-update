#pragma once
#include "Tag.h"
#include "System.h"

class ByteArrayTag : public Tag
{
#ifdef XSDK_PORT
	// Constructor arguments are borrowed. This owns decoded or copied data.
	unique_ptr<byte[]> ownedData;
#endif
public:
	byteArray data;
	
	ByteArrayTag(const wstring &name) : Tag(name) { }
	ByteArrayTag(const wstring &name, byteArray data) : Tag(name) {this->data = data; }			// 4J - added ownData param
	
	void write(DataOutput *dos)
	{
		dos->writeInt(data.length);
		dos->write(data);
	}

	void load(DataInput *dis)
	{
		int length = dis->readInt();
#ifdef XSDK_PORT
		if (length < 0) throw DataFormatError();
		if (NbtReadLimits *limits = dis->nbtLimits()) limits->consumeArray(length, sizeof(byte));
		ownedData.reset(length != 0 ? new byte[length] : NULL);
		data = byteArray(ownedData.get(), length);
		if (!dis->readFully(data)) throw DataFormatError();
#else
		
		if ( data.data ) delete[] data.data;
		data  = byteArray(length);
		dis->readFully(data);
#endif
	}

	byte getId() { return TAG_Byte_Array; }

	wstring toString()
	{
		static wchar_t buf[32];
		swprintf(buf, 32, L"[%u bytes]",data.length);
		return wstring( buf );
	}

	bool equals(Tag *obj)
	{
		if (Tag::equals(obj))
		{
			ByteArrayTag *o = (ByteArrayTag *) obj;
			return ((data.data == NULL && o->data.data == NULL) || (data.data != NULL && data.length == o->data.length && memcmp(data.data, o->data.data, data.length) == 0) );
		}
		return false;
	}

	Tag *copy()
	{
#ifdef XSDK_PORT
		unique_ptr<ByteArrayTag> result(new ByteArrayTag(getName()));
		if (data.length == 0) return result.release();
		result->ownedData.reset(new byte[data.length]);
		result->data = byteArray(result->ownedData.get(), data.length);
		System::arraycopy(data, 0, &result->data, 0, data.length);
		return result.release();
#else
		byteArray cp = byteArray(data.length);
		System::arraycopy(data, 0, &cp, 0, data.length);
		return new ByteArrayTag(getName(), cp);
#endif
	}
};
