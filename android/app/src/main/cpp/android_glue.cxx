// Android-specific glue for the BZFlag Quest build.
#include <jni.h>
#include <android/log.h>
#include <ares.h>

extern "C" JNIEXPORT void JNICALL
Java_org_bzflag_quest_BZFlagActivity_nativeInitAres(JNIEnv* env, jclass, jobject connectivityManager)
{
    // Since Android 8, c-ares cannot read DNS servers from system properties;
    // it needs the ConnectivityManager through JNI instead.
    JavaVM* vm = nullptr;
    env->GetJavaVM(&vm);
    ares_library_init_jvm(vm);
    int rc = ares_library_init_android(connectivityManager);
    __android_log_print(rc == ARES_SUCCESS ? ANDROID_LOG_INFO : ANDROID_LOG_ERROR, "BZFlag",
                        "c-ares Android init: %s", ares_strerror(rc));
}

// ---------------------------------------------------------------------------
// BZFlag prints diagnostics with printf/std::cout. On Android stdout/stderr go
// nowhere, so forward them to logcat (tag "BZFlag-stdout").
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

static int s_logPipe[2];

static void* logThread(void*)
{
    char buf[1024];
    ssize_t n;
    while ((n = read(s_logPipe[0], buf, sizeof(buf) - 1)) > 0)
    {
        if (buf[n - 1] == '\n') --n;
        buf[n] = 0;
        __android_log_write(ANDROID_LOG_INFO, "BZFlag-stdout", buf);
    }
    return nullptr;
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*, void*)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    if (pipe(s_logPipe) == 0)
    {
        dup2(s_logPipe[1], STDOUT_FILENO);
        dup2(s_logPipe[1], STDERR_FILENO);
        pthread_t t;
        if (pthread_create(&t, nullptr, logThread, nullptr) == 0)
            pthread_detach(t);
    }
    return JNI_VERSION_1_6;
}
