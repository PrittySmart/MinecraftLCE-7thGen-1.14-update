#include "stdafx.h"
#include "File.h"
#include "FileHandle.h"

#include <cerrno>
#include <climits>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace XsdkCompat {
FileHandle::FileHandle(const File &file, FileMode mode)
{
    std::string path;
    for (wchar_t c : file.getPath()) {
        // Match the legacy filename encoding and reject embedded NULs.
        if (c <= 0 || c > 127) {
            setError(EINVAL);
            return;
        }
        path += c == L'\\' ? '/' : static_cast<char>(c);
    }

    // OPEN_ALWAYS starts at byte zero and keeps an existing file's tail.
    const int flags = mode == FileMode::Read ? O_RDONLY : O_WRONLY | O_CREAT;
    do {
        m_fd = ::open(path.c_str(), flags | O_NONBLOCK, 0666);
    } while (m_fd < 0 && errno == EINTR);
    if (m_fd < 0) {
        setError(errno);
        return;
    }

    struct stat info = {};
    if (fstat(m_fd, &info) != 0) {
        setError(errno);
    } else if (!S_ISREG(info.st_mode)) {
        setError(S_ISDIR(info.st_mode) ? EISDIR : EINVAL);
    }
    if (m_error != 0) close();
}

FileHandle::~FileHandle()
{
    close();
}

int FileHandle::read(void *buffer, unsigned int length)
{
    if (length == 0) return 0;

    ssize_t count;
    do {
        count = ::read(m_fd, buffer, std::min<unsigned int>(length, INT_MAX));
    } while (count < 0 && errno == EINTR);
    if (count < 0) setError(errno);
    return count <= 0 ? -1 : static_cast<int>(count);
}

void FileHandle::write(const void *buffer, unsigned int length)
{
    const auto *next = static_cast<const unsigned char *>(buffer);
    while (length != 0) {
        const ssize_t count = ::write(m_fd, next, std::min<unsigned int>(length, INT_MAX));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            setError(count < 0 ? errno : EIO);
            return;
        }
        next += count;
        length -= static_cast<unsigned int>(count);
    }
}

long long FileHandle::skip(long long count)
{
    if (count <= 0) return 0;

    struct stat info = {};
    const off_t position = lseek(m_fd, 0, SEEK_CUR);
    if (position < 0 || fstat(m_fd, &info) != 0) {
        setError(errno);
        return 0;
    }
    if (position >= info.st_size) return 0;

    const auto step = static_cast<off_t>(std::min<long long>(count, info.st_size - position));
    if (lseek(m_fd, step, SEEK_CUR) >= 0) return step;
    setError(errno);
    return 0;
}

void FileHandle::flush()
{
    int result;
    do {
        result = fsync(m_fd);
    } while (result != 0 && errno == EINTR);
    if (result != 0) setError(errno);
}

void FileHandle::close()
{
    if (m_fd < 0) return;
    if (::close(m_fd) != 0) setError(errno);
    m_fd = -1;
}

void FileHandle::setError(int code)
{
    if (m_error == 0) m_error = code;
}
}
