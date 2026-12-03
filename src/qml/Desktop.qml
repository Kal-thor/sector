import QtQuick
Item {
    id:desktopCanvas
    readonly property bool releasing: fencesBackend.itemDragActive === true
    readonly property bool drawing: fencesBackend.drawing === true
    // The sector whose title bar a dragged sector is over (it becomes a tab on drop).
    property string tabDropTarget: ""
    // Tab stack host id -> open at its edge, so switching tabs keeps a revealed stack open.
    property var stackRevealed: ({})
    function scheduleMask() {maskTimer.restart();}
    function reportMask() {
        var regions=[];
        // While a fence item is being dragged, the whole surface takes input so
        // a drop on empty desktop releases it (the stock desktop below would
        // otherwise try to move the file onto itself).
        if(releasing||drawing)regions.push({x:0,y:0,width:Math.ceil(width),height:Math.ceil(height)});
        for(var i=0;i<fences.count;i++) {
            var f=fences.itemAt(i);if(!f||!f.visible)continue;
            var r=f.visibleRect();
            if(r.width>0&&r.height>0)regions.push({x:Math.floor(f.x+r.x),y:Math.floor(f.y+r.y),width:Math.ceil(r.width),height:Math.ceil(r.height)});
        }
        fencesBackend.updateMask(outputName,regions);
    }
    onReleasingChanged:scheduleMask()
    onDrawingChanged:scheduleMask()
    Timer {id:maskTimer;interval:0;onTriggered:desktopCanvas.reportMask()}
    DropArea {
        // Below the fences: a drop on a fence still goes to that fence.
        id:releaseArea
        objectName:"releaseArea"
        anchors.fill:parent
        enabled:desktopCanvas.releasing
        keys:["application/x-sector-fence-item"]
        property string token:""
        onEntered:drag=>{
            var value=String(drag.getDataAsString("application/x-sector-fence-item"));
            if(!value.length||value.length>1024){drag.accepted=false;return;}
            token=value;drag.accept(Qt.CopyAction);
        }
        onExited:token=""
        onDropped:drop=>{
            var value=token;token="";
            if(value.length&&fencesBackend.ReleaseDesktopItem(value,fencesBackend.desktopUrl))drop.accept(Qt.CopyAction);
            else drop.accepted=false;
        }
    }
    Repeater {
        id:fences;model:fencesBackend
        onItemAdded:desktopCanvas.scheduleMask()
        onItemRemoved:desktopCanvas.scheduleMask()
        delegate:FenceTile {
            required property var model
            backend:fencesBackend
            canvas:desktopCanvas
            record:model.record
            visible:record.screen===outputName&&!record.closed&&!record.tabHidden&&!fencesBackend.quickHidden
            onMaskChanged:desktopCanvas.scheduleMask()
        }
    }
    onWidthChanged:scheduleMask()
    DrawOverlay {
        anchors.fill:parent;z:1000
        backend:fencesBackend
        screenName:outputName
    }
    onHeightChanged:scheduleMask()
    Connections {
        target:fencesBackend
        function onVirtualDesktopChanged() {for(var i=0;i<fences.count;i++){var f=fences.itemAt(i);if(f)f.desktopSwitched();}}
    }
    Component.onCompleted:scheduleMask()
}
