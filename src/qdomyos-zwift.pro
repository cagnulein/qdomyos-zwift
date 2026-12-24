include(qdomyos-zwift.pri)

# The icon of the exe and of the window; not in the .pri: the static library of the tests has no resources
win32: RC_ICONS = $$PWD/../icons/Windows/qz.ico

QMAKE_IOS_DEPLOYMENT_TARGET = 15.0
QMAKE_DEVELOPMENT_TEAM = 6335M7T29D
QMAKE_CODE_SIGN_IDENTITY = "iPhone Developer"
QMAKE_CODE_SIGN_STYLE = Automatic