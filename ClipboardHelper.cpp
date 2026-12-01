#include "ClipboardHelper.hpp"

#include <Geode/Geode.hpp>
#include <iomanip>
#include <sstream>

#ifdef GEODE_IS_ANDROID
#include <jni.h>
#endif

using namespace geode::prelude;

namespace gdmod {

std::string ClipboardHelper::formatPosition(const cocos2d::CCPoint& pos) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(5)
        << "X: " << static_cast<double>(pos.x)
        << ", Y: " << static_cast<double>(pos.y);
    return oss.str();
}

#ifdef GEODE_IS_ANDROID
namespace {

bool setAndroidClipboardViaJni(const std::string& text) {
    auto* vm = cocos2d::JniHelper::getJavaVM();
    if (!vm) {
        log::error("ClipboardHelper: JavaVM is null");
        return false;
    }

    JNIEnv* env = nullptr;
    bool attachedHere = false;
    const jint envStatus = vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (envStatus == JNI_EDETACHED) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env) {
            log::error("ClipboardHelper: failed to attach thread to JVM");
            return false;
        }
        attachedHere = true;
    } else if (envStatus != JNI_OK || !env) {
        log::error("ClipboardHelper: failed to get JNIEnv");
        return false;
    }

    bool success = false;
    jclass activityClass = env->FindClass("org/cocos2dx/lib/Cocos2dxActivity");
    if (activityClass) {
        jmethodID getContextMethod = env->GetStaticMethodID(
            activityClass, "getContext", "()Landroid/content/Context;"
        );
        if (getContextMethod) {
            jobject context = env->CallStaticObjectMethod(activityClass, getContextMethod);
            if (context) {
                jclass contextClass = env->FindClass("android/content/Context");
                jfieldID clipboardServiceField = contextClass
                    ? env->GetStaticFieldID(contextClass, "CLIPBOARD_SERVICE", "Ljava/lang/String;")
                    : nullptr;
                jmethodID getSystemServiceMethod = contextClass
                    ? env->GetMethodID(contextClass, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;")
                    : nullptr;

                jstring serviceName = clipboardServiceField
                    ? static_cast<jstring>(env->GetStaticObjectField(contextClass, clipboardServiceField))
                    : nullptr;

                jobject clipboardService = (serviceName && getSystemServiceMethod)
                    ? env->CallObjectMethod(context, getSystemServiceMethod, serviceName)
                    : nullptr;

                jclass clipDataClass = env->FindClass("android/content/ClipData");
                jmethodID newPlainTextMethod = clipDataClass
                    ? env->GetStaticMethodID(
                          clipDataClass,
                          "newPlainText",
                          "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Landroid/content/ClipData;"
                      )
                    : nullptr;

                jclass clipboardMgrClass = env->FindClass("android/content/ClipboardManager");
                jmethodID setPrimaryClipMethod = clipboardMgrClass
                    ? env->GetMethodID(
                          clipboardMgrClass,
                          "setPrimaryClip",
                          "(Landroid/content/ClipData;)V"
                      )
                    : nullptr;

                jstring labelJStr = env->NewStringUTF("GD Position");
                jstring textJStr = env->NewStringUTF(text.c_str());

                jobject clipData = (newPlainTextMethod && labelJStr && textJStr)
                    ? env->CallStaticObjectMethod(clipDataClass, newPlainTextMethod, labelJStr, textJStr)
                    : nullptr;

                if (clipboardService && clipData && setPrimaryClipMethod) {
                    env->CallVoidMethod(clipboardService, setPrimaryClipMethod, clipData);
                    if (!env->ExceptionCheck()) {
                        success = true;
                    } else {
                        env->ExceptionClear();
                    }
                }

                if (clipData) env->DeleteLocalRef(clipData);
                if (textJStr) env->DeleteLocalRef(textJStr);
                if (labelJStr) env->DeleteLocalRef(labelJStr);
                if (clipboardService) env->DeleteLocalRef(clipboardService);
                if (serviceName) env->DeleteLocalRef(serviceName);
                if (clipboardMgrClass) env->DeleteLocalRef(clipboardMgrClass);
                if (clipDataClass) env->DeleteLocalRef(clipDataClass);
                if (contextClass) env->DeleteLocalRef(contextClass);
                env->DeleteLocalRef(context);
            }
            env->DeleteLocalRef(activityClass);
        }
    }

    if (attachedHere) {
        vm->DetachCurrentThread();
    }

    return success;
}

} // namespace
#endif

bool ClipboardHelper::copyToSystemClipboard(const std::string& text) {
    if (text.empty()) {
        return false;
    }

#ifdef GEODE_IS_ANDROID
    if (setAndroidClipboardViaJni(text)) {
        return true;
    }
#endif
    return geode::utils::clipboard::write(text);
}

} // namespace gdmod
