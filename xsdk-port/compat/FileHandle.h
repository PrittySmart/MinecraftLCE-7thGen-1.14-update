#pragma once

class File;

namespace XsdkCompat {
enum class FileMode { Read, Write };

class FileHandle
{
public:
    FileHandle(const File &file, FileMode mode);
    ~FileHandle();
    FileHandle(const FileHandle &) = delete;
    FileHandle &operator=(const FileHandle &) = delete;

    int read(void *buffer, unsigned int length);
    void write(const void *buffer, unsigned int length);
    long long skip(long long count);
    void flush();
    void close();

    // Keep the first error so callers can distinguish I/O failure from EOF.
    int error() const { return m_error; }
    void setError(int code);

private:
    int m_fd = -1;
    int m_error = 0;
};
}
