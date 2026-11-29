import QtQuick
import org.kde.kirigami as Kirigami
// "Draw a fence" mode: covers the screen (the helper lifts its surfaces above
// windows while drawing); drag a box with either button, Esc or a click cancels.
FocusScope {
    id:overlay
    property var backend
    property string screenName
    readonly property bool active: backend && backend.drawing === true
    property point origin
    property bool dragging:false
    visible:active
    focus:active
    onActiveChanged:{dragging=false;if(active)forceActiveFocus();}
    Component.onCompleted:if(active)forceActiveFocus()
    Keys.onEscapePressed:event=>{event.accepted=true;dragging=false;backend.cancelDrawing();}
    Rectangle {anchors.fill:parent;color:Qt.rgba(0,0,0,0.25)}
    Rectangle {
        anchors.horizontalCenter:parent.horizontalCenter;y:Kirigami.Units.gridUnit*3
        visible:!overlay.dragging
        width:hint.implicitWidth+Kirigami.Units.gridUnit*2;height:hint.implicitHeight+Kirigami.Units.gridUnit
        radius:height/2;color:Kirigami.Theme.backgroundColor;opacity:0.92
        Text {id:hint;anchors.centerIn:parent;text:"Drag to draw a new fence · Esc to cancel";color:Kirigami.Theme.textColor}
    }
    Rectangle {
        id:band
        objectName:"drawBand"
        visible:overlay.dragging
        radius:10
        color:Qt.alpha(Kirigami.Theme.highlightColor,0.22)
        border.width:2;border.color:Kirigami.Theme.highlightColor
    }
    MouseArea {
        anchors.fill:parent
        acceptedButtons:Qt.LeftButton|Qt.RightButton
        cursorShape:Qt.CrossCursor
        function track(mouse) {
            band.x=Math.max(0,Math.min(overlay.origin.x,mouse.x));
            band.y=Math.max(0,Math.min(overlay.origin.y,mouse.y));
            band.width=Math.min(overlay.width,Math.max(overlay.origin.x,mouse.x))-band.x;
            band.height=Math.min(overlay.height,Math.max(overlay.origin.y,mouse.y))-band.y;
        }
        onPressed:mouse=>{overlay.origin=Qt.point(mouse.x,mouse.y);band.width=0;band.height=0;overlay.dragging=false;}
        onPositionChanged:mouse=>{
            if(!pressed)return;
            if(!overlay.dragging&&Math.abs(mouse.x-overlay.origin.x)+Math.abs(mouse.y-overlay.origin.y)<Qt.styleHints.startDragDistance)return;
            overlay.dragging=true;track(mouse);
        }
        onReleased:mouse=>{
            if(overlay.dragging)track(mouse);
            const box=overlay.dragging?[band.x,band.y,band.width,band.height]:[overlay.origin.x,overlay.origin.y,0,0];
            overlay.dragging=false;
            // The backend treats a click or a tiny box as cancel.
            overlay.backend.finishDrawing(overlay.screenName,Math.round(box[0]),Math.round(box[1]),Math.round(box[2]),Math.round(box[3]));
        }
    }
}
