#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <arpa/inet.h>
#include <errno.h>
#include <jni.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#define LOG_TAG "VelqiDisplayJNI"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

inline uint16_t readU16BE(const uint8_t *p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

inline uint32_t readU32BE(const uint8_t *p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

inline int32_t readS32BE(const uint8_t *p) {
    return static_cast<int32_t>(readU32BE(p));
}

inline void writeU16BE(uint8_t *p, uint16_t v) {
    p[0] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[1] = static_cast<uint8_t>(v & 0xFF);
}

inline void writeU32BE(uint8_t *p, uint32_t v) {
    p[0] = static_cast<uint8_t>((v >> 24) & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[3] = static_cast<uint8_t>(v & 0xFF);
}

class VelqiDisplayClient {
public:
    VelqiDisplayClient(JavaVM *vm, jobject callbackObj)
        : m_vm(vm), m_callback(callbackObj) {}

    ~VelqiDisplayClient() {
        disconnect();
        setSurface(nullptr);
    }

    void setSurface(ANativeWindow *win) {
        std::lock_guard<std::mutex> lk(m_surfaceMutex);
        if (m_window) {
            ANativeWindow_release(m_window);
            m_window = nullptr;
        }
        m_window = win;
        m_windowConfiguredW = 0;
        m_windowConfiguredH = 0;
        if (m_window && m_fbWidth > 0 && m_fbHeight > 0) {
            presentLocked();
        }
    }

    void setShowCursor(bool show) {
        m_showCursor.store(show);
        std::lock_guard<std::mutex> lk(m_surfaceMutex);
        if (m_window && m_fbWidth > 0 && m_fbHeight > 0) {
            presentLocked();
        }
    }

    bool connectUnix(const std::string &socketPath, int initialW, int initialH) {
        disconnect();
        m_supportsExtDesktopSize.store(false);
        m_socketPath = socketPath;
        m_pendingResizeW.store(initialW);
        m_pendingResizeH.store(initialH);
        m_running.store(true);
        m_thread = std::thread(&VelqiDisplayClient::runLoop, this);
        return true;
    }

    void disconnect() {
        m_running.store(false);
        int fd = m_fd.exchange(-1);
        if (fd >= 0) {
            ::shutdown(fd, SHUT_RDWR);
            ::close(fd);
        }
        if (m_thread.joinable()) {
            m_thread.join();
        }
    }

    void sendPointer(int x, int y, int buttonMask) {
        int clampedX = std::max(0, std::min(x, std::max(0, m_fbWidth.load() - 1)));
        int clampedY = std::max(0, std::min(y, std::max(0, m_fbHeight.load() - 1)));
        m_pointerX.store(clampedX);
        m_pointerY.store(clampedY);

        uint8_t msg[6];
        msg[0] = 5; // PointerEvent
        msg[1] = static_cast<uint8_t>(buttonMask & 0xFF);
        writeU16BE(msg + 2, static_cast<uint16_t>(clampedX));
        writeU16BE(msg + 4, static_cast<uint16_t>(clampedY));
        sendAll(msg, sizeof(msg));

        if (m_showCursor.load()) {
            std::lock_guard<std::mutex> lk(m_surfaceMutex);
            if (m_window && m_fbWidth > 0 && m_fbHeight > 0) {
                presentLocked();
            }
        }
    }

    void sendKey(uint32_t keysym, bool down) {
        uint8_t msg[8];
        msg[0] = 4; // KeyEvent
        msg[1] = down ? 1 : 0;
        msg[2] = 0;
        msg[3] = 0;
        writeU32BE(msg + 4, keysym);
        sendAll(msg, sizeof(msg));
    }

    void requestResize(int w, int h) {
        if (w < 320 || h < 320 || w > 4096 || h > 4096) return;
        // Align to even dimensions for X11 RandR compatibility
        w &= ~1;
        h &= ~1;
        m_pendingResizeW.store(w);
        m_pendingResizeH.store(h);
        if (!m_supportsExtDesktopSize.load()) return;
        if (w != width() || h != height()) sendSetDesktopSize(w, h);
    }

    void sendClipboard(const std::string &text) {
        std::vector<uint8_t> msg(8 + text.size());
        msg[0] = 6; // ClientCutText
        msg[1] = 0;
        msg[2] = 0;
        msg[3] = 0;
        writeU32BE(msg.data() + 4, static_cast<uint32_t>(text.size()));
        if (!text.empty()) {
            std::memcpy(msg.data() + 8, text.data(), text.size());
        }
        sendAll(msg.data(), msg.size());
    }

    int width() const { return m_fbWidth.load(); }
    int height() const { return m_fbHeight.load(); }
    bool isConnected() const { return m_connected.load(); }

private:
    bool readExact(int fd, uint8_t *buf, size_t len) {
        size_t got = 0;
        while (got < len && m_running.load()) {
            struct pollfd pfd{fd, POLLIN, 0};
            int pr = ::poll(&pfd, 1, 250);
            if (pr == 0) continue;
            if (pr < 0) {
                if (errno == EINTR) continue;
                return false;
            }
            if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
                if (!(pfd.revents & POLLIN)) return false;
            }
            ssize_t n = ::recv(fd, buf + got, len - got, 0);
            if (n <= 0) {
                if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
                return false;
            }
            got += static_cast<size_t>(n);
        }
        return got == len;
    }

    bool skipExact(int fd, size_t len) {
        uint8_t scratch[4096];
        while (len > 0) {
            size_t chunk = std::min(len, sizeof(scratch));
            if (!readExact(fd, scratch, chunk)) return false;
            len -= chunk;
        }
        return true;
    }

    bool sendAll(const uint8_t *data, size_t len) {
        std::lock_guard<std::mutex> lk(m_writeMutex);
        int fd = m_fd.load();
        if (fd < 0) return false;
        size_t sent = 0;
        while (sent < len) {
            ssize_t n = ::send(fd, data + sent, len - sent, MSG_NOSIGNAL);
            if (n <= 0) {
                if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
                return false;
            }
            sent += static_cast<size_t>(n);
        }
        return true;
    }

    void sendSetDesktopSize(int w, int h) {
        // RFB SetDesktopSize (message type 251) with 1 primary RandR output
        uint8_t msg[24];
        std::memset(msg, 0, sizeof(msg));
        msg[0] = 251;
        msg[1] = 0;
        writeU16BE(msg + 2, static_cast<uint16_t>(w));
        writeU16BE(msg + 4, static_cast<uint16_t>(h));
        msg[6] = 1; // number of screens
        msg[7] = 0;
        writeU32BE(msg + 8, m_screenId.load());
        writeU16BE(msg + 12, 0); // x
        writeU16BE(msg + 14, 0); // y
        writeU16BE(msg + 16, static_cast<uint16_t>(w));
        writeU16BE(msg + 18, static_cast<uint16_t>(h));
        writeU32BE(msg + 20, m_screenFlags.load());
        sendAll(msg, sizeof(msg));
    }

    bool requestUpdate(bool incremental, int w, int h) {
        uint8_t req[10];
        req[0] = 3; // FramebufferUpdateRequest
        req[1] = incremental ? 1 : 0;
        writeU16BE(req + 2, 0);
        writeU16BE(req + 4, 0);
        writeU16BE(req + 6, static_cast<uint16_t>(w));
        writeU16BE(req + 8, static_cast<uint16_t>(h));
        return sendAll(req, sizeof(req));
    }

    void presentLocked() {
        if (!m_window || !m_frameReady) return;
        const int w = m_fbWidth.load();
        const int h = m_fbHeight.load();
        if (w <= 0 || h <= 0 || m_fb.size() < static_cast<size_t>(w) * static_cast<size_t>(h)) return;

        if (m_windowConfiguredW != w || m_windowConfiguredH != h) {
            if (ANativeWindow_setBuffersGeometry(m_window, w, h, WINDOW_FORMAT_RGBA_8888) != 0) return;
            m_windowConfiguredW = w;
            m_windowConfiguredH = h;
        }

        ANativeWindow_Buffer buf{};
        if (ANativeWindow_lock(m_window, &buf, nullptr) != 0) return;

        // A recycled buffer can still have the pre-rotation geometry. Never
        // post stale rows, or treat a 16-bit surface as RGBA.
        if (buf.width != w || buf.height != h || buf.stride < w ||
            buf.format != WINDOW_FORMAT_RGBA_8888) {
            if (buf.bits && buf.height > 0 && buf.width > 0 && buf.stride >= buf.width &&
                (buf.format == WINDOW_FORMAT_RGB_565 || buf.format == WINDOW_FORMAT_RGBA_8888))
                std::memset(buf.bits, 0, size_t(buf.stride) * buf.height *
                    (buf.format == WINDOW_FORMAT_RGB_565 ? 2u : 4u));
            ANativeWindow_unlockAndPost(m_window);
            m_windowConfiguredW = m_windowConfiguredH = 0;
            return;
        }
        const int copyW = std::min(w, static_cast<int>(buf.width));
        const int copyH = std::min(h, static_cast<int>(buf.height));
        uint32_t *dst = static_cast<uint32_t *>(buf.bits);
        const uint32_t *src = m_fb.data();

        for (int y = 0; y < copyH; ++y) {
            std::memcpy(dst + static_cast<size_t>(y) * buf.stride,
                        src + static_cast<size_t>(y) * w,
                        static_cast<size_t>(copyW) * sizeof(uint32_t));
        }

        // Composite lightweight software cursor in Trackpad/Mouse mode
        if (m_showCursor.load()) {
            const int px = m_pointerX.load();
            const int py = m_pointerY.load();
            if (!m_cursorRgba.empty() && m_cursorW > 0 && m_cursorH > 0) {
                const int ox = px - m_cursorHotX;
                const int oy = py - m_cursorHotY;
                for (int cy = 0; cy < m_cursorH; ++cy) {
                    int dy = oy + cy;
                    if (dy < 0 || dy >= copyH) continue;
                    for (int cx = 0; cx < m_cursorW; ++cx) {
                        int dx = ox + cx;
                        if (dx < 0 || dx >= copyW) continue;
                        if (m_cursorMask[static_cast<size_t>(cy) * m_cursorW + cx]) {
                            dst[static_cast<size_t>(dy) * buf.stride + dx] =
                                m_cursorRgba[static_cast<size_t>(cy) * m_cursorW + cx] | 0xFF000000u;
                        }
                    }
                }
            } else {
                // Crisp fallback arrow pointer if server hasn't sent a cursor sprite yet
                static const char *kArrow[14] = {
                    "X.............",
                    "XX............",
                    "XOX...........",
                    "XOOX..........",
                    "XOOOX.........",
                    "XOOOOX........",
                    "XOOOOOX.......",
                    "XOOOOOOX......",
                    "XOOOOOOOX.....",
                    "XOOOOXXXXX....",
                    "XOOXOOX.......",
                    "XOX.XOOX......",
                    "XX...XOOX.....",
                    "......XX......"
                };
                for (int cy = 0; cy < 14; ++cy) {
                    int dy = py + cy;
                    if (dy < 0 || dy >= copyH) continue;
                    for (int cx = 0; cx < 14; ++cx) {
                        int dx = px + cx;
                        if (dx < 0 || dx >= copyW) continue;
                        char ch = kArrow[cy][cx];
                        if (ch == 'X') {
                            dst[static_cast<size_t>(dy) * buf.stride + dx] = 0xFF141617u;
                        } else if (ch == 'O') {
                            dst[static_cast<size_t>(dy) * buf.stride + dx] = 0xFFF3F6F4u;
                        }
                    }
                }
            }
        }

        ANativeWindow_unlockAndPost(m_window);
    }

    void notifyState(bool connected, const std::string &errorMsg) {
        if (!m_vm || !m_callback) return;
        JNIEnv *env = nullptr;
        bool attached = false;
        if (m_vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK) {
            if (m_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
            attached = true;
        }
        jclass cls = env->GetObjectClass(m_callback);
        jmethodID mid = env->GetMethodID(cls, "onNativeConnectionState", "(ZLjava/lang/String;)V");
        if (mid) {
            jstring jerr = env->NewStringUTF(errorMsg.c_str());
            env->CallVoidMethod(m_callback, mid, connected ? JNI_TRUE : JNI_FALSE, jerr);
            env->DeleteLocalRef(jerr);
        }
        env->DeleteLocalRef(cls);
        if (attached) m_vm->DetachCurrentThread();
    }

    void notifyResized(int w, int h) {
        if (!m_vm || !m_callback) return;
        JNIEnv *env = nullptr;
        bool attached = false;
        if (m_vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK) {
            if (m_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
            attached = true;
        }
        jclass cls = env->GetObjectClass(m_callback);
        jmethodID mid = env->GetMethodID(cls, "onNativeDesktopResized", "(II)V");
        if (mid) {
            env->CallVoidMethod(m_callback, mid, w, h);
        }
        env->DeleteLocalRef(cls);
        if (attached) m_vm->DetachCurrentThread();
    }

    void notifyClipboard(const std::string &text) {
        if (!m_vm || !m_callback) return;
        JNIEnv *env = nullptr;
        bool attached = false;
        if (m_vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK) {
            if (m_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
            attached = true;
        }
        jclass cls = env->GetObjectClass(m_callback);
        jmethodID mid = env->GetMethodID(cls, "onNativeServerClipboard", "(Ljava/lang/String;)V");
        if (mid) {
            jstring jtxt = env->NewStringUTF(text.c_str());
            env->CallVoidMethod(m_callback, mid, jtxt);
            env->DeleteLocalRef(jtxt);
        }
        env->DeleteLocalRef(cls);
        if (attached) m_vm->DetachCurrentThread();
    }

    void runLoop() {
        int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0) {
            notifyState(false, "Failed to create AF_UNIX socket");
            return;
        }

        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        if (m_socketPath.size() >= sizeof(addr.sun_path)) {
            ::close(fd);
            notifyState(false, "X11 Unix socket path too long");
            return;
        }
        std::strncpy(addr.sun_path, m_socketPath.c_str(), sizeof(addr.sun_path) - 1);

        bool connected = false;
        for (int attempt = 0; attempt < 50 && m_running.load(); ++attempt) {
            if (::connect(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) == 0) {
                connected = true;
                break;
            }
            ::usleep(120 * 1000);
        }
        if (!connected) {
            ::close(fd);
            notifyState(false, "Timed out connecting to embedded X11 display socket");
            return;
        }

        m_fd.store(fd);

        // 1. RFB 3.8 ProtocolVersion handshake
        uint8_t ver[12];
        if (!readExact(fd, ver, 12)) {
            cleanupDisconnect("Failed reading RFB server version");
            return;
        }
        const char *clientVer = "RFB 003.008\n";
        if (!sendAll(reinterpret_cast<const uint8_t *>(clientVer), 12)) {
            cleanupDisconnect("Failed sending RFB client version");
            return;
        }

        // 2. Security handshake (expect SecurityType None = 1 on private 0600 AF_UNIX socket)
        uint8_t numSec = 0;
        if (!readExact(fd, &numSec, 1) || numSec == 0) {
            cleanupDisconnect("X11 display server rejected security handshake");
            return;
        }
        std::vector<uint8_t> secTypes(numSec);
        if (!readExact(fd, secTypes.data(), numSec)) {
            cleanupDisconnect("Failed reading security types");
            return;
        }
        uint8_t chosen = 1;
        if (!sendAll(&chosen, 1)) {
            cleanupDisconnect("Failed selecting security type");
            return;
        }
        uint8_t secRes[4];
        if (!readExact(fd, secRes, 4) || readU32BE(secRes) != 0) {
            cleanupDisconnect("X11 display security verification failed");
            return;
        }

        // 3. ClientInit (shared = 1) & ServerInit
        uint8_t shared = 1;
        if (!sendAll(&shared, 1)) {
            cleanupDisconnect("Failed sending ClientInit");
            return;
        }
        uint8_t initBuf[24];
        if (!readExact(fd, initBuf, 24)) {
            cleanupDisconnect("Failed reading ServerInit");
            return;
        }
        int initW = readU16BE(initBuf);
        int initH = readU16BE(initBuf + 2);
        uint32_t nameLen = readU32BE(initBuf + 20);
        if (nameLen > 0 && !skipExact(fd, nameLen)) {
            cleanupDisconnect("Failed reading desktop name");
            return;
        }

        {
            std::lock_guard<std::mutex> lk(m_surfaceMutex);
            m_fbWidth.store(initW);
            m_fbHeight.store(initH);
            m_frameReady = false;
            m_fb.assign(static_cast<size_t>(initW) * static_cast<size_t>(initH), 0xFF141617u);
        }

        // 4. SetPixelFormat: 32bpp RGBA_8888 (matches Android ANativeWindow directly!)
        uint8_t spf[20];
        std::memset(spf, 0, sizeof(spf));
        spf[0] = 0;  // SetPixelFormat
        spf[4] = 32; // bits-per-pixel
        spf[5] = 24; // depth
        spf[6] = 0;  // little-endian
        spf[7] = 1;  // true-color
        writeU16BE(spf + 8, 255);  // red-max
        writeU16BE(spf + 10, 255); // green-max
        writeU16BE(spf + 12, 255); // blue-max
        spf[14] = 0;  // red-shift
        spf[15] = 8;  // green-shift
        spf[16] = 16; // blue-shift
        if (!sendAll(spf, sizeof(spf))) {
            cleanupDisconnect("Failed sending SetPixelFormat");
            return;
        }

        // 5. SetEncodings: Raw(0), DesktopSize(-223), ExtendedDesktopSize(-308), Cursor(-239)
        const int32_t encs[] = {0, -223, -308, -239};
        uint8_t setEnc[4 + sizeof(encs)];
        setEnc[0] = 2; // SetEncodings
        setEnc[1] = 0;
        writeU16BE(setEnc + 2, 4);
        for (int i = 0; i < 4; ++i) {
            writeU32BE(setEnc + 4 + i * 4, static_cast<uint32_t>(encs[i]));
        }
        if (!sendAll(setEnc, sizeof(setEnc))) {
            cleanupDisconnect("Failed sending SetEncodings");
            return;
        }

        m_connected.store(true);
        notifyResized(initW, initH);
        notifyState(true, "");

        // Initial full frame request
        if (!requestUpdate(false, initW, initH)) {
            cleanupDisconnect("Failed requesting initial frame");
            return;
        }

        // 6. Main RFB message loop
        std::vector<uint8_t> rowBuf;
        while (m_running.load()) {
            uint8_t msgType = 0;
            if (!readExact(fd, &msgType, 1)) break;

            if (msgType == 0) {
                // FramebufferUpdate
                uint8_t hdr[3];
                if (!readExact(fd, hdr, 3)) break;
                uint16_t numRects = readU16BE(hdr + 1);
                bool frameDirty = false;
                bool sizeChanged = false;

                for (uint16_t r = 0; r < numRects; ++r) {
                    uint8_t rh[12];
                    if (!readExact(fd, rh, 12)) {
                        m_running.store(false);
                        break;
                    }
                    uint16_t rx = readU16BE(rh);
                    uint16_t ry = readU16BE(rh + 2);
                    uint16_t rw = readU16BE(rh + 4);
                    uint16_t rhgt = readU16BE(rh + 6);
                    int32_t enc = readS32BE(rh + 8);

                    if (rw > 4096 || rhgt > 4096 ||
                        ((enc == -223 || enc == -308) && (!rw || !rhgt))) {
                        m_running.store(false);
                        break;
                    }
                    if (enc == 0) {
                        // Raw RGBA_8888
                        size_t byteCount = static_cast<size_t>(rw) * static_cast<size_t>(rhgt) * 4;
                        rowBuf.resize(byteCount);
                        if (!readExact(fd, rowBuf.data(), byteCount)) {
                            m_running.store(false);
                            break;
                        }
                        std::lock_guard<std::mutex> lk(m_surfaceMutex);
                        int curW = m_fbWidth.load();
                        int curH = m_fbHeight.load();
                        const uint32_t *src = reinterpret_cast<const uint32_t *>(rowBuf.data());
                        for (uint16_t y = 0; y < rhgt; ++y) {
                            int dy = ry + y;
                            if (dy >= curH) break;
                            int maxX = std::min<int>(rw, curW - rx);
                            if (maxX <= 0) continue;
                            uint32_t *dst = m_fb.data() + static_cast<size_t>(dy) * curW + rx;
                            const uint32_t *srow = src + static_cast<size_t>(y) * rw;
                            for (int x = 0; x < maxX; ++x) {
                                dst[x] = srow[x] | 0xFF000000u;
                            }
                        }
                        frameDirty = true;
                    } else if (enc == 1) {
                        // CopyRect
                        uint8_t srcPos[4];
                        if (!readExact(fd, srcPos, 4)) {
                            m_running.store(false);
                            break;
                        }
                        uint16_t sx = readU16BE(srcPos);
                        uint16_t sy = readU16BE(srcPos + 2);
                        std::lock_guard<std::mutex> lk(m_surfaceMutex);
                        int curW = m_fbWidth.load();
                        int curH = m_fbHeight.load();
                        std::vector<uint32_t> tmp(static_cast<size_t>(rw) * rhgt);
                        for (uint16_t y = 0; y < rhgt; ++y) {
                            int srcY = sy + y;
                            if (srcY >= curH) break;
                            int cw = std::min<int>(rw, curW - sx);
                            if (cw > 0) {
                                std::memcpy(tmp.data() + static_cast<size_t>(y) * rw,
                                            m_fb.data() + static_cast<size_t>(srcY) * curW + sx,
                                            static_cast<size_t>(cw) * sizeof(uint32_t));
                            }
                        }
                        for (uint16_t y = 0; y < rhgt; ++y) {
                            int dstY = ry + y;
                            if (dstY >= curH) break;
                            int cw = std::min<int>(rw, curW - rx);
                            if (cw > 0) {
                                std::memcpy(m_fb.data() + static_cast<size_t>(dstY) * curW + rx,
                                            tmp.data() + static_cast<size_t>(y) * rw,
                                            static_cast<size_t>(cw) * sizeof(uint32_t));
                            }
                        }
                        frameDirty = true;
                    } else if (enc == -223) {
                        // DesktopSize pseudo-encoding
                        std::lock_guard<std::mutex> lk(m_surfaceMutex);
                        m_fbWidth.store(rw);
                        m_fbHeight.store(rhgt);
                        m_frameReady = false;
                        m_fb.assign(static_cast<size_t>(rw) * rhgt, 0xFF141617u);
                        sizeChanged = true;
                    } else if (enc == -308) {
                        // ExtendedDesktopSize pseudo-encoding
                        uint8_t extHdr[4];
                        if (!readExact(fd, extHdr, 4)) {
                            m_running.store(false);
                            break;
                        }
                        uint8_t numScreens = extHdr[0];
                        for (uint8_t s = 0; s < numScreens; ++s) {
                            uint8_t sc[16];
                            if (!readExact(fd, sc, 16)) {
                                m_running.store(false);
                                break;
                            }
                            if (s == 0) {
                                m_screenId.store(readU32BE(sc));
                                m_screenFlags.store(readU32BE(sc + 12));
                            }
                        }
                        // A refused client resize carries a result code, not a new size.
                        if (rx == 1 && ry != 0) continue;
                        m_supportsExtDesktopSize.store(true);
                        {
                            std::lock_guard<std::mutex> lk(m_surfaceMutex);
                            if (m_fbWidth.load() != rw || m_fbHeight.load() != rhgt) {
                                m_fbWidth.store(rw);
                                m_fbHeight.store(rhgt);
                                m_frameReady = false;
                                m_fb.assign(static_cast<size_t>(rw) * rhgt, 0xFF141617u);
                                sizeChanged = true;
                            }
                        }
                        // If Android requested a specific initial/rotated size, send SetDesktopSize now
                        int wantW = m_pendingResizeW.load();
                        int wantH = m_pendingResizeH.load();
                        if (wantW >= 320 && wantH >= 320 && (wantW != rw || wantH != rhgt)) {
                            sendSetDesktopSize(wantW, wantH);
                        }
                    } else if (enc == -239) {
                        // Cursor pseudo-encoding
                        size_t pixBytes = static_cast<size_t>(rw) * rhgt * 4;
                        size_t maskRow = (static_cast<size_t>(rw) + 7) / 8;
                        size_t maskBytes = maskRow * rhgt;
                        std::vector<uint8_t> pix(pixBytes);
                        std::vector<uint8_t> mask(maskBytes);
                        if ((pixBytes > 0 && !readExact(fd, pix.data(), pixBytes)) ||
                            (maskBytes > 0 && !readExact(fd, mask.data(), maskBytes))) {
                            m_running.store(false);
                            break;
                        }
                        std::lock_guard<std::mutex> lk(m_surfaceMutex);
                        m_cursorW = rw;
                        m_cursorH = rhgt;
                        m_cursorHotX = rx;
                        m_cursorHotY = ry;
                        m_cursorRgba.resize(static_cast<size_t>(rw) * rhgt);
                        m_cursorMask.assign(static_cast<size_t>(rw) * rhgt, 0);
                        if (pixBytes > 0) {
                            std::memcpy(m_cursorRgba.data(), pix.data(), pixBytes);
                        }
                        for (uint16_t y = 0; y < rhgt; ++y) {
                            for (uint16_t x = 0; x < rw; ++x) {
                                uint8_t b = mask[static_cast<size_t>(y) * maskRow + (x / 8)];
                                if (b & (0x80 >> (x % 8))) {
                                    m_cursorMask[static_cast<size_t>(y) * rw + x] = 1;
                                }
                            }
                        }
                        frameDirty = true;
                    } else {
                        LOGW("Unsupported RFB encoding: %d", enc);
                        m_running.store(false);
                        break;
                    }
                }

                if (sizeChanged) {
                    notifyResized(m_fbWidth.load(), m_fbHeight.load());
                }
                if (frameDirty && !sizeChanged && m_running.load()) {
                    std::lock_guard<std::mutex> lk(m_surfaceMutex);
                    m_frameReady = true;
                    presentLocked();
                }
                if (m_running.load()) {
                    if (!requestUpdate(!sizeChanged, m_fbWidth.load(), m_fbHeight.load())) break;
                }
            } else if (msgType == 1) {
                // SetColourMapEntries
                uint8_t hdr[5];
                if (!readExact(fd, hdr, 5)) break;
                uint16_t nCols = readU16BE(hdr + 3);
                if (!skipExact(fd, static_cast<size_t>(nCols) * 6)) break;
            } else if (msgType == 2) {
                // Bell (no payload)
            } else if (msgType == 3) {
                // ServerCutText (bidirectional clipboard)
                uint8_t hdr[7];
                if (!readExact(fd, hdr, 7)) break;
                uint32_t len = readU32BE(hdr + 3);
                if (len <= 1024 * 1024) {
                    std::string clip(len, '\0');
                    if (len > 0 && !readExact(fd, reinterpret_cast<uint8_t *>(clip.data()), len)) break;
                    notifyClipboard(clip);
                } else if (!skipExact(fd, len)) {
                    break;
                }
            } else {
                LOGW("Unexpected RFB server message type: %u", msgType);
                break;
            }
        }

        cleanupDisconnect("X11 display connection closed");
    }

    void cleanupDisconnect(const std::string &reason) {
        m_connected.store(false);
        int fd = m_fd.exchange(-1);
        if (fd >= 0) ::close(fd);
        notifyState(false, reason);
    }

    JavaVM *m_vm = nullptr;
    jobject m_callback = nullptr; // global ref owned by JNI wrapper
    std::string m_socketPath;
    std::atomic<int> m_fd{-1};
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_connected{false};
    std::atomic<bool> m_supportsExtDesktopSize{false};
    std::atomic<uint32_t> m_screenId{0};
    std::atomic<uint32_t> m_screenFlags{0};
    std::atomic<int> m_fbWidth{0};
    std::atomic<int> m_fbHeight{0};
    std::atomic<int> m_pendingResizeW{0};
    std::atomic<int> m_pendingResizeH{0};
    std::atomic<int> m_pointerX{0};
    std::atomic<int> m_pointerY{0};
    std::atomic<bool> m_showCursor{false};

    std::mutex m_writeMutex;
    bool m_frameReady = false; // guarded by m_surfaceMutex
    std::mutex m_surfaceMutex;
    ANativeWindow *m_window = nullptr;
    int m_windowConfiguredW = 0;
    int m_windowConfiguredH = 0;
    std::vector<uint32_t> m_fb;
    int m_cursorW = 0;
    int m_cursorH = 0;
    int m_cursorHotX = 0;
    int m_cursorHotY = 0;
    std::vector<uint32_t> m_cursorRgba;
    std::vector<uint8_t> m_cursorMask;

    std::thread m_thread;
};

struct NativeHandle {
    VelqiDisplayClient *client = nullptr;
    jobject globalCallback = nullptr;
};

} // namespace

extern "C" {

JNIEXPORT jlong JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeCreate(JNIEnv *env, jobject thiz) {
    JavaVM *vm = nullptr;
    env->GetJavaVM(&vm);
    jobject gRef = env->NewGlobalRef(thiz);
    auto *h = new NativeHandle();
    h->globalCallback = gRef;
    h->client = new VelqiDisplayClient(vm, gRef);
    return reinterpret_cast<jlong>(h);
}

JNIEXPORT void JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeDestroy(JNIEnv *env, jobject, jlong ptr) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    if (!h) return;
    delete h->client;
    if (h->globalCallback) env->DeleteGlobalRef(h->globalCallback);
    delete h;
}

JNIEXPORT void JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeSetSurface(JNIEnv *env, jobject, jlong ptr, jobject surface) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    if (!h || !h->client) return;
    ANativeWindow *win = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
    h->client->setSurface(win);
}

JNIEXPORT jboolean JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeConnect(JNIEnv *env, jobject, jlong ptr,
                                                             jstring socketPath, jint initW, jint initH) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    if (!h || !h->client || !socketPath) return JNI_FALSE;
    const char *cstr = env->GetStringUTFChars(socketPath, nullptr);
    std::string path(cstr ? cstr : "");
    env->ReleaseStringUTFChars(socketPath, cstr);
    return h->client->connectUnix(path, initW, initH) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeDisconnect(JNIEnv *, jobject, jlong ptr) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    if (h && h->client) h->client->disconnect();
}

JNIEXPORT void JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeSendPointer(JNIEnv *, jobject, jlong ptr,
                                                                 jint x, jint y, jint buttonMask) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    if (h && h->client) h->client->sendPointer(x, y, buttonMask);
}

JNIEXPORT void JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeSendKey(JNIEnv *, jobject, jlong ptr,
                                                             jint keysym, jboolean down) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    if (h && h->client) h->client->sendKey(static_cast<uint32_t>(keysym), down == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeRequestResize(JNIEnv *, jobject, jlong ptr,
                                                                   jint width, jint height) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    if (h && h->client) h->client->requestResize(width, height);
}

JNIEXPORT void JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeSendClipboard(JNIEnv *env, jobject, jlong ptr, jstring text) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    if (!h || !h->client || !text) return;
    const char *cstr = env->GetStringUTFChars(text, nullptr);
    std::string s(cstr ? cstr : "");
    env->ReleaseStringUTFChars(text, cstr);
    h->client->sendClipboard(s);
}

JNIEXPORT void JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeSetShowCursor(JNIEnv *, jobject, jlong ptr, jboolean show) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    if (h && h->client) h->client->setShowCursor(show == JNI_TRUE);
}

JNIEXPORT jint JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeGetWidth(JNIEnv *, jobject, jlong ptr) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    return (h && h->client) ? h->client->width() : 0;
}

JNIEXPORT jint JNICALL
Java_dev_velqios_desktop_runtime_DisplayBridge_nativeGetHeight(JNIEnv *, jobject, jlong ptr) {
    auto *h = reinterpret_cast<NativeHandle *>(ptr);
    return (h && h->client) ? h->client->height() : 0;
}

} // extern "C"
