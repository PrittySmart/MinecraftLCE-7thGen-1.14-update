#pragma once
// 4J Stu - Represents Java standard lib abstract

#include "OutputStream.h"
#ifdef XSDK_PORT
#include "compat/FileHandle.h"
#endif

class FileOutputStream : public OutputStream
{
public:
	FileOutputStream(const File &file);
	virtual ~FileOutputStream();
	virtual void write(unsigned int b);
	virtual void write(byteArray b);
	virtual void write(byteArray b, unsigned int offset, unsigned int length);
	virtual void close();
#ifdef XSDK_PORT
	virtual void flush();
	int error() const { return m_file.error(); }
#else
	virtual void flush() {}
#endif

private:
#ifdef XSDK_PORT
	XsdkCompat::FileHandle m_file;
#else
	HANDLE m_fileHandle;
#endif
};
