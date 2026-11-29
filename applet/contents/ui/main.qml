import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC
import org.kde.plasma.plasmoid
import org.kde.kirigami as Kirigami
import org.kde.plasma.workspace.dbus as DBus
PlasmoidItem {
    id:root
    property string message: "Desktop-only fences · original files stay put"
    function call(method) {
        DBus.SessionBus.asyncCall({service:"io.github.kal_thor.sector",path:"/Fences",iface:"io.github.kal_thor.sector",member:method},
            result=>{message="Desktop-only fences · original files stay put";},
            error=>{message="Could not start Fences: "+error.message;});
    }
    toolTipMainText:"Sector"
    toolTipSubText:"Create and manage desktop fences"
    compactRepresentation: QQC.ToolButton {
        icon.name:"view-grid"
        Accessible.name:"Sector"
        onClicked:root.expanded=!root.expanded
    }
    fullRepresentation: ColumnLayout {
        Layout.minimumWidth:280;Layout.minimumHeight:160
        QQC.Label {text:"Sector";font.bold:true;font.pointSize:14;Layout.margins:12}
        QQC.Button {text:"New fence";icon.name:"list-add";Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:12;onClicked:{root.call("CreateFence");root.expanded=false;}}
        QQC.Button {text:"Manage fences & settings";icon.name:"configure";Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:12;onClicked:{root.call("ShowSettings");root.expanded=false;}}
        QQC.Label {text:root.message;wrapMode:Text.WordWrap;Layout.fillWidth:true;Layout.margins:12;opacity:0.7}
    }
    Component.onCompleted:call("State")
}
