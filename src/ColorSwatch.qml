import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.15

// The round sample of a colour in ColorComboBox and in its list. `value` - a colour as a setting keeps it, a name
// ("grey") or a code ("#3366cc"); anything else shows an empty circle with the sign #
Rectangle {
    id: swatch

    property string value: ""
    // Qt.lighter() gives null for a text that is not a colour, a wrong text given to `color` is an error in the log
    readonly property bool valid: value !== "" && Qt.lighter(value, 1.0) !== null

    width: 24
    height: width
    radius: width / 2
    color: valid ? value : "transparent"
    // the edge, so white is seen on a white page and black on a dark one
    border.width: 1
    border.color: window.ui.modern ? window.ui.alpha(window.ui.textMain, 0.38) : Material.hintTextColor

    Label {
        visible: !swatch.valid
        anchors.centerIn: parent
        text: "#"
        font.pixelSize: Math.round(swatch.width * 0.6)
        color: swatch.border.color
        Accessible.ignored: true
    }
}
