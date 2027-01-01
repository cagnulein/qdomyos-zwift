#include "androidstatusbar.h"
#include <QQmlEngine>
#include <QDebug>
#include <QGuiApplication>
#include <QFont>
#include <QMutex>
#include <QSettings>

#ifdef Q_OS_ANDROID
#include <QtAndroid>
#include <QAndroidJniEnvironment>
#endif
#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

AndroidStatusBar* AndroidStatusBar::m_instance = nullptr;

// The JNI callbacks below run on the Android UI thread. The object lives on the Qt thread and is
// deleted with the QML engine when main() returns, while the activity can outlive it: if the
// activity is paused at that moment (e.g. the screen is off), Qt finishes it only once it is resumed.
static QBasicMutex instanceMutex;

AndroidStatusBar::AndroidStatusBar(QObject *parent) : QObject(parent)
{
    QMutexLocker locker(&instanceMutex);
    m_instance = this;
#ifdef Q_OS_ANDROID
    // Android gives the insets to the activity when its window is shown, usually before QML creates this
    // object: there was nobody to take those, and Android sends them again only when something changes
    // or a view asks. Without them the page lies under the status bar (API 31+), so they are asked for here
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity", "requestInsets", "()V");
    QAndroidJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
#endif
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    // Neither Qt nor the QML Screen object reports a new safe area (lockscreen.mm), e.g. when the
    // status bar comes back over a full screen window on a phone without a notch: the window keeps
    // its size then, so QML has nothing else to read it again on. UIKit calls back on the main thread
    lockscreen::setSafeAreaChangedCallback([]() {
        if (m_instance)
            emit m_instance->safeAreaChanged();
    });
    // Nor does Qt 5.15 report the switch between light and dark appearance (lockscreen.mm).
    // Queued: QML reads the appearance and repaints after UIKit has finished the trait change, not
    // inside its callback
    lockscreen::setSystemThemeChangedCallback([]() {
        if (m_instance)
            QMetaObject::invokeMethod(m_instance, "systemThemeChanged", Qt::QueuedConnection);
    });
#endif
}

AndroidStatusBar::~AndroidStatusBar()
{
    QMutexLocker locker(&instanceMutex);
    if (m_instance == this)
        m_instance = nullptr;
}

AndroidStatusBar* AndroidStatusBar::instance()
{
    return m_instance;
}

void AndroidStatusBar::registerQmlType()
{
    qmlRegisterSingletonType<AndroidStatusBar>("AndroidStatusBar", 1, 0, "AndroidStatusBar",
        [](QQmlEngine *engine, QJSEngine *scriptEngine) -> QObject* {
            Q_UNUSED(engine)
            Q_UNUSED(scriptEngine)
            return new AndroidStatusBar();
        });
}

int AndroidStatusBar::apiLevel() const
{
#ifdef Q_OS_ANDROID
    return QAndroidJniObject::callStaticMethod<jint>("org/cagnulen/qdomyoszwift/CustomQtActivity", "getApiLevel", "()I");
#else
    return 0;
#endif
}

double AndroidStatusBar::systemFontScale() const
{
#ifdef Q_OS_ANDROID
    QAndroidJniObject context = QtAndroid::androidContext();
    if (!context.isValid())
        return 1.0;
    QAndroidJniObject resources = context.callObjectMethod("getResources", "()Landroid/content/res/Resources;");
    QAndroidJniObject configuration = resources.isValid()
        ? resources.callObjectMethod("getConfiguration", "()Landroid/content/res/Configuration;")
        : QAndroidJniObject();
    QAndroidJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return 1.0;
    }
    if (!configuration.isValid())
        return 1.0;
    const jfloat scale = configuration.getField<jfloat>("fontScale");
    return scale > 0 ? scale : 1.0;
#elif defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    return lockscreen::systemFontScale();
#elif defined(Q_OS_IOS)
    // The qmake build has no ios/lockscreen.mm (IO_UNDER_QT). Qt gives the app font the size of the
    // body text, 17 at the default system text size: the same scale, read when QZ starts
    const QFont font = QGuiApplication::font();
    const double size = font.pixelSize() > 0 ? font.pixelSize() : font.pointSizeF();
    return size > 0 ? size / 17.0 : 1.0;
#else
    return 1.0;
#endif
}

bool AndroidStatusBar::systemDarkMode() const
{
#ifdef Q_OS_ANDROID
    // The dark theme of the system came with Android 10 (API 29). Before it the night bit is
    // usually "not night" on phones and gym consoles alike, and following it would turn the page
    // light, while the look these users know is the dark classic one.
    if (apiLevel() < 29)
        return true;
    QAndroidJniObject context = QtAndroid::androidContext();
    if (!context.isValid())
        return true;
    QAndroidJniObject resources = context.callObjectMethod("getResources", "()Landroid/content/res/Resources;");
    QAndroidJniObject configuration = resources.isValid()
        ? resources.callObjectMethod("getConfiguration", "()Landroid/content/res/Configuration;")
        : QAndroidJniObject();
    QAndroidJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return true;
    }
    if (!configuration.isValid())
        return true;
    const jint uiMode = configuration.getField<jint>("uiMode");
    // Configuration.UI_MODE_NIGHT_MASK = 0x30, UI_MODE_NIGHT_YES = 0x20
    return (uiMode & 0x30) == 0x20;
#elif defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    return lockscreen::systemDarkMode();
#elif defined(Q_OS_WIN)
    // Qt 5.15 has no public call for it (QStyleHints::colorScheme() came with 6.5) and reads the same value inside
    const QSettings personalize(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        QSettings::NativeFormat);
    return darkFromAppsUseLightTheme(personalize.value(QStringLiteral("AppsUseLightTheme")));
#else
    return true;
#endif
}

void AndroidStatusBar::setSystemBarsColor(const QColor &color, bool dark, bool modern) const
{
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    Q_UNUSED(modern)
    lockscreen::setSystemBarsColor(color.redF(), color.greenF(), color.blueF(), dark);
#elif defined(Q_OS_ANDROID)
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity", "setSystemBars",
                                              "(IZZ)V", static_cast<jint>(color.rgba()),
                                              static_cast<jboolean>(modern), static_cast<jboolean>(dark));
    QAndroidJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
#else
    Q_UNUSED(color)
    Q_UNUSED(dark)
    Q_UNUSED(modern)
#endif
}

void AndroidStatusBar::setSystemBarsHidden(bool hidden) const
{
#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity", "setSystemBarsHidden",
                                              "(Z)V", static_cast<jboolean>(hidden));
    QAndroidJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
#else
    Q_UNUSED(hidden)
#endif
}

void AndroidStatusBar::setBackGestureExclusion(int x, int y, int width, int height) const
{
#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/CustomQtActivity", "setBackGestureExclusion",
                                              "(IIII)V", static_cast<jint>(x), static_cast<jint>(y),
                                              static_cast<jint>(x + width), static_cast<jint>(y + height));
    QAndroidJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
#else
    Q_UNUSED(x)
    Q_UNUSED(y)
    Q_UNUSED(width)
    Q_UNUSED(height)
#endif
}

QVariantMap AndroidStatusBar::safeAreaInsets() const
{
    double top = 0, bottom = 0, left = 0, right = 0, width = 0, height = 0;
#if defined(Q_OS_IOS) && !defined(IO_UNDER_QT)
    lockscreen::safeAreaInsets(&top, &bottom, &left, &right, &width, &height);
#endif
    return QVariantMap{{QStringLiteral("top"), top},     {QStringLiteral("bottom"), bottom},
                       {QStringLiteral("left"), left},   {QStringLiteral("right"), right},
                       {QStringLiteral("width"), width}, {QStringLiteral("height"), height}};
}

void AndroidStatusBar::onInsetsChanged(int top, int bottom, int left, int right, int waterfallTop,
                                        int waterfallBottom, int waterfallLeft, int waterfallRight)
{
    if (m_top != top || m_bottom != bottom || m_left != left || m_right != right ||
        m_waterfallTop != waterfallTop || m_waterfallBottom != waterfallBottom ||
        m_waterfallLeft != waterfallLeft || m_waterfallRight != waterfallRight) {
        m_top = top;
        m_bottom = bottom;
        m_left = left;
        m_right = right;
        m_waterfallTop = waterfallTop;
        m_waterfallBottom = waterfallBottom;
        m_waterfallLeft = waterfallLeft;
        m_waterfallRight = waterfallRight;
        qDebug() << "Insets changed - Top:" << m_top << "Bottom:" << m_bottom << "Left:" << m_left
                 << "Right:" << m_right << "WaterfallTop:" << m_waterfallTop
                 << "WaterfallBottom:" << m_waterfallBottom << "WaterfallLeft:" << m_waterfallLeft
                 << "WaterfallRight:" << m_waterfallRight;
        emit insetsChanged();
    }
}

void AndroidStatusBar::onSystemBarSideInsetsChanged(int left, int right)
{
    if (m_systemBarLeft != left || m_systemBarRight != right) {
        m_systemBarLeft = left;
        m_systemBarRight = right;
        qDebug() << "System bar side insets changed - Left:" << m_systemBarLeft << "Right:" << m_systemBarRight;
        emit insetsChanged();
    }
}

#ifdef Q_OS_ANDROID
// JNI method with standard naming convention
extern "C" JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_onInsetsChanged(JNIEnv *env, jobject thiz, jint top,
                                                                    jint bottom, jint left, jint right,
                                                                    jint waterfallTop, jint waterfallBottom,
                                                                    jint waterfallLeft, jint waterfallRight)
{
    Q_UNUSED(env);
    Q_UNUSED(thiz);
    // Queued: the slot and its insetsChanged() run on the Qt thread, where the QML bindings live.
    // The lock keeps the object from being deleted before the call is posted; a deleted object
    // drops its pending calls.
    QMutexLocker locker(&instanceMutex);
    if (AndroidStatusBar::instance()) {
        QMetaObject::invokeMethod(AndroidStatusBar::instance(), "onInsetsChanged", Qt::QueuedConnection,
                                  Q_ARG(int, top), Q_ARG(int, bottom), Q_ARG(int, left), Q_ARG(int, right),
                                  Q_ARG(int, waterfallTop), Q_ARG(int, waterfallBottom),
                                  Q_ARG(int, waterfallLeft), Q_ARG(int, waterfallRight));
    }
}

extern "C" JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_onSystemThemeChanged(JNIEnv *env, jclass clazz)
{
    Q_UNUSED(env);
    Q_UNUSED(clazz);
    // Queued, as onInsetsChanged: the signal reaches QML on the Qt thread
    QMutexLocker locker(&instanceMutex);
    if (AndroidStatusBar::instance())
        QMetaObject::invokeMethod(AndroidStatusBar::instance(), "systemThemeChanged", Qt::QueuedConnection);
}

extern "C" JNIEXPORT void JNICALL
Java_org_cagnulen_qdomyoszwift_CustomQtActivity_onSystemBarSideInsetsChanged(JNIEnv *env, jobject thiz, jint left,
                                                                                 jint right)
{
    Q_UNUSED(env);
    Q_UNUSED(thiz);
    QMutexLocker locker(&instanceMutex);
    if (AndroidStatusBar::instance()) {
        QMetaObject::invokeMethod(AndroidStatusBar::instance(), "onSystemBarSideInsetsChanged", Qt::QueuedConnection,
                                  Q_ARG(int, left), Q_ARG(int, right));
    }
}
#endif
