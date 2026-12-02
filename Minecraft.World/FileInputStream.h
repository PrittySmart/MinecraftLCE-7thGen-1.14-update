#pragma once
// 4J Stu - Represents Java standard library class

#include "InputStream.h"
#ifdef XSDK_PORT
#include "compat/FileHandle.h"
#endif

class FileInputStream : public InputStream
{
public:
	FileInputStream(const File &file);
	virtual ~FileInputStream();
	virtual int read();
	virtual int read(byteArray b);
	virtual int read(byteArray b, unsigned int offset, unsigned int length);
	virtual void close();
	virtual __int64 skip(__int64 n);

#ifdef XSDK_PORT
	int error() const { return m_file.error(); }
#endif

private:
#ifdef XSDK_PORT
	XsdkCompat::FileHandle m_file;
#else
	HANDLE m_fileHandle;
#endif

};
