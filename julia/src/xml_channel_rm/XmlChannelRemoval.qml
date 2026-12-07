import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import jlqml

ApplicationWindow {
    id: window
    title: "Remove XML channels"
    visible: true
    width: 580
    height: 320
    minimumWidth: layout.implicitWidth + 32
    minimumHeight: layout.implicitHeight + 32
    property string filePath: ""

    ButtonGroup { id: channels; exclusive: false }

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 72
            color: window.palette.base
            border.color: dropArea.containsDrag ? window.palette.highlight : window.palette.mid
            radius: 4

            Label {
                anchors.fill: parent
                anchors.margins: 8
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.WrapAnywhere
                textFormat: Text.PlainText
                text: window.filePath || "Drop one measurement XML file here"
            }

            DropArea {
                id: dropArea
                anchors.fill: parent
                onDropped: function(drop) {
                    window.filePath = drop.hasUrls && drop.urls.length === 1
                        ? Julia.dropped_xml(drop.urls[0].toString()) : ""
                    status.text = window.filePath ? "" : "Drop one existing local .xml file."
                    if (window.filePath)
                        drop.acceptProposedAction()
                }
            }
        }

        Label { text: "Channels to remove:" }
        RowLayout {
            Repeater {
                model: 8
                CheckBox {
                    required property int index
                    text: index.toString()
                    ButtonGroup.group: channels
                }
            }
        }

        Button {
            text: "Run"
            enabled: window.filePath !== "" && channels.checkState !== Qt.Unchecked
            onClicked: {
                const ids = channels.buttons.filter(b => b.checked).map(b => b.text).join(" ")
                const error = Julia.remove_selected(window.filePath, ids)
                if (error) {
                    status.text = error
                } else {
                    status.text = "Removed channels " + ids + ". XML and ATS backups have the .bak suffix."
                    channels.checkState = Qt.Unchecked
                }
            }
        }
        Label {
            id: status
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
        }
    }
}
