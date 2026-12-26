#include <android/log.h>
#include <errno.h>
#include <jni.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstring>
#include <string>

#define LOG_TAG "VelqiAudioJNI"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

extern "C" {

JNIEXPORT jint JNICALL
Java_dev_velqios_desktop_runtime_AudioBridge_nativeConnectUnix(JNIEnv *env, jobject, jstring socketPath) {
    if (!socketPath) return -1;
    const char *cstr = env->GetStringUTFChars(socketPath, nullptr);
    std::string path(cstr ? cstr : "");
    env->ReleaseStringUTFChars(socketPath, cstr);

    int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof(addr.sun_path)) {
        ::close(fd);
        return -1;
    }
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);

    if (::connect(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    LOGI("Connected to PulseAudio PCM AF_UNIX socket: %s", path.c_str());
    return fd;
}

JNIEXPORT jint JNICALL
Java_dev_velqios_desktop_runtime_AudioBridge_nativeReadPcm(JNIEnv *env, jobject, jint fd,
                                                           jbyteArray buffer, jint maxBytes, jint timeoutMs) {
    if (fd < 0 || !buffer || maxBytes <= 0) return -1;
    struct pollfd pfd{fd, POLLIN, 0};
    int pr = ::poll(&pfd, 1, timeoutMs);
    if (pr == 0) return 0; // timeout, keep polling cleanly
    if (pr < 0) {
        return (errno == EINTR) ? 0 : -1;
    }
    if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) && !(pfd.revents & POLLIN)) {
        return -1;
    }

    jbyte *ptr = env->GetByteArrayElements(buffer, nullptr);
    if (!ptr) return -1;
    ssize_t n = ::recv(fd, ptr, static_cast<size_t>(maxBytes), 0);
    env->ReleaseByteArrayElements(buffer, ptr, 0);
    if (n < 0) {
        return (errno == EINTR || errno == EAGAIN) ? 0 : -1;
    }
    return n == 0 ? -1 : static_cast<jint>(n);
}

JNIEXPORT void JNICALL
Java_dev_velqios_desktop_runtime_AudioBridge_nativeClose(JNIEnv *, jobject, jint fd) {
    if (fd >= 0) {
        ::shutdown(fd, SHUT_RDWR);
        ::close(fd);
    }
}

} // extern "C"
