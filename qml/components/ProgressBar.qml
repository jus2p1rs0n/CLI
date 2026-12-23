import QtQuick
import "."

Tube {
    property int thickness: 12
    property color tone: M3.lite
    implicitHeight: thickness
    hi: tone
}
