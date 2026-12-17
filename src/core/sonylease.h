#pragma once

#include <QString>
#ifdef Q_OS_LINUX
#include <QCryptographicHash>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cerrno>
#include <cstddef>
#include <cstring>
#endif

namespace AstroSony {

// Shared by the Linux GUI, hardware utility and INDI driver. An abstract
// socket reserves a USB identity across processes (also across users) without
// a writable shared lock directory, stale lock files or a listening service.
class SonyLease final {
public:
    SonyLease() = default;
    SonyLease(const SonyLease &) = delete;
    SonyLease &operator=(const SonyLease &) = delete;
    ~SonyLease() { release(); }

    QString acquire(const QString &id)
    {
#ifdef Q_OS_LINUX
        if (fd_ >= 0) return {}; // The same worker retrying the same camera.
        const auto name = "astrosony-" + QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha256).toHex();
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::memcpy(address.sun_path + 1, name.constData(), name.size());
        fd_ = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (fd_ < 0 || ::bind(fd_, reinterpret_cast<sockaddr *>(&address),
                             offsetof(sockaddr_un, sun_path) + 1 + name.size()) != 0) {
            const int code = errno;
            release();
            if (code == EADDRINUSE)
                return QStringLiteral("Sony camera is already in use. Disconnect it in AstroSony or Ekos before connecting here.");
            return QStringLiteral("Could not reserve exclusive Sony camera access (%1).").arg(code);
        }
#else
        Q_UNUSED(id);
#endif
        return {};
    }

    void release()
    {
#ifdef Q_OS_LINUX
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
#endif
    }
private:
#ifdef Q_OS_LINUX
    int fd_ = -1;
#endif
};

} // namespace AstroSony
