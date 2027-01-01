import QtQuick 2.12

// Opened in place of a page with a web view when the build has no QtWebView module (main.qml)
Item {
    WebViewNotice {
        missing: true
    }
}
