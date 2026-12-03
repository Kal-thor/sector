import QtQuick
import QtQuick.Controls as QQC
import org.kde.kirigami as Kirigami
import org.kde.plasma.extras as PlasmaExtras
// Loading plasma.core sets up the Plasma theme for KSvg; without it the
// Highlight's "widgets/viewitem" frame finds no graphics and draws nothing.
import org.kde.plasma.core as PlasmaCore

Item {
    id: root
    // Fences sit on the desktop, so they keep the active colours whether or not the
    // helper window has focus; otherwise clicking the desktop switches them to KDE's
    // inactive palette (e.g. a darker selection colour on the hidden bar).
    // Setting "dimWhenUnfocused" (off by default) brings back the inactive colours.
    readonly property bool dimWhenUnfocused: backend && backend.settings ? backend.settings.dimWhenUnfocused === true : false
    // Thumbnails and folder previews like Dolphin (setting "showPreviews", on by default).
    readonly property bool showPreviews: backend && backend.settings ? backend.settings.showPreviews !== false : true
    Kirigami.Theme.colorGroup: dimWhenUnfocused && !Window.active ? Kirigami.Theme.Inactive : Kirigami.Theme.Active
    Kirigami.Theme.inherit: false
    required property var backend
    required property var canvas
    required property var record
    property string selectedUrl: ""
    function selectedIndex() {return record.items.findIndex(function(item){return item.url===selectedUrl;});}
    function selectIndex(index) {
        if(index<0||index>=record.items.length)return;
        selectedUrl=record.items[index].url;forceActiveFocus(Qt.MouseFocusReason);
        var tile=itemRepeater.itemAt(index);
        if(tile)scroll.contentY=Math.max(0,Math.min(Math.max(0,scroll.contentHeight-scroll.height),
            tile.y<scroll.contentY?tile.y:tile.y+tile.height>scroll.contentY+scroll.height?tile.y+tile.height-scroll.height:scroll.contentY));
    }
    onRecordChanged: {
        if(record&&(record.closed||record.rolledUp||selectedIndex()<0)){selectedUrl="";focus=false;}
    }
    Keys.onPressed:event=>{
        var index=selectedIndex();
        if(index<0||record.closed||record.rolledUp||!visible)return;
        var columns=Math.max(1,Math.floor((flow.width+flow.spacing)/(cellWidth+flow.spacing)));
        var item=record.items[index];event.accepted=true;
        switch(event.key) {
        case Qt.Key_Left:if(index%columns>0)selectIndex(index-1);break;
        case Qt.Key_Right:if(index%columns<columns-1)selectIndex(index+1);break;
        case Qt.Key_Up:selectIndex(index-columns);break;
        case Qt.Key_Down:selectIndex(index+columns);break;
        case Qt.Key_Home:selectIndex(0);break;
        case Qt.Key_End:selectIndex(record.items.length-1);break;
        case Qt.Key_Return:case Qt.Key_Enter:
            if(isFolder)backend.activateItem(record.id,item.url);
            else if(item.exists)backend.openItem(item.url);else backend.itemMenu(record.id,item.url);break;
        case Qt.Key_Backspace:if(isFolder)backend.FolderUp(record.id);break;
        case Qt.Key_F2:if(!isFolder&&!record.locked&&item.exists)backend.renameItemDialog(record.id,item.url);break;
        case Qt.Key_Menu:
            if(isFolder){var p=mapToGlobal(width/2,height/2);backend.folderItemMenu(record.id,item.url,p.x,p.y);}
            else backend.itemMenu(record.id,item.url);break;
        case Qt.Key_Escape:selectedUrl="";focus=false;break;
        default:event.accepted=false;
        }
    }
    // Sector surfaces are on every virtual desktop and stay the focused window across a
    // switch, so a selection would hold a docked sector open over the next desktop.
    function desktopSwitched() {
        selectedUrl="";focus=false;
        if(!pointerOver)hideNow();
    }
    readonly property var options: backend.settings
    readonly property string edge: record.dock
    readonly property bool verticalEdge: edge === "left" || edge === "right"
    readonly property bool centred: record.titleCentered === true
    // Icon size in px, resolved by the helper (desktop, global or this fence's own).
    readonly property int iconPx: record.iconSize > 0 ? record.iconSize : 64
    // Same cell width as Folder View: icon + a grid unit of label room each side.
    readonly property int cellWidth: iconPx + 2*Kirigami.Units.gridUnit + 2*Kirigami.Units.smallSpacing
    // Shows a folder's real files (like Folder View) instead of dropped shortcuts.
    readonly property bool isFolder: typeof record.folder === "string" && record.folder.length > 0
    readonly property var crumbs: isFolder && record.crumbs ? record.crumbs : []
    readonly property bool buttonsShown: record.titleButtons !== false
    // Optional name tab shown on the edge while the fence is hidden.
    readonly property bool titleTab: record.hiddenTitle === true && edge !== "none"
    TextMetrics {id:tabMetrics;text:root.record.title;font.bold:true}
    readonly property bool busy: titleMouse.pressed || resizeMouse.pressed || record.busy || drops.containsDrag || scroll.dragging || scroll.flicking || backend.itemDragActive === true || (activeFocus && selectedUrl.length>0) || dropChooser.visible
    property bool shown: edge === "none"
    property real progress: edge === "none" || shown ? 1 : 0
    readonly property int thickness: Math.max(1, Math.min(titleTab ? Math.max(options.handleThickness, Math.ceil(tabMetrics.height)+8) : options.handleThickness,verticalEdge?width:height))
    // A name tab spans the whole edge of the fence, like a slim title bar.
    readonly property real tabLength: Math.min(!titleTab && options.handleLength > 0 ? options.handleLength : (verticalEdge?height:width),verticalEdge?height:width)
    // The helper's active-group colours; Kirigami.Theme turns to the inactive palette
    // once the desktop has focus (the pinned colorGroup above only holds for the basic theme).
    readonly property var themeColors: !dimWhenUnfocused && backend && backend.themeColors ? backend.themeColors : null
    readonly property color themeHighlight: themeColors ? themeColors.highlight : Kirigami.Theme.highlightColor
    readonly property color themeHighlightedText: themeColors ? themeColors.highlightedText : Kirigami.Theme.highlightedTextColor
    readonly property color themeBackground: themeColors ? themeColors.background : Kirigami.Theme.backgroundColor
    readonly property color themeText: themeColors ? themeColors.text : Kirigami.Theme.textColor
    readonly property color baseColor: record.followTheme ? themeBackground : record.color
    readonly property color textColor: record.followTheme ? root.themeText : ((baseColor.r*0.299+baseColor.g*0.587+baseColor.b*0.114)>0.6 ? "#161616":"#f5f5f5")
    signal maskChanged()
    function openMenu(item, x, y) {openMenuFor(record.id,item,x,y);}
    function openMenuFor(id, item, x, y) {var p=item.mapToGlobal(x,y);backend.fenceMenu(id,p.x,p.y);}
    // Tabs: this sector is one of several stacked together (only the shown one is drawn).
    readonly property bool tabbed: record.tabs !== undefined && record.tabs.length > 1
    readonly property bool tabDropTarget: canvas && canvas.tabDropTarget !== undefined && canvas.tabDropTarget === record.id
    function tabAt(item, x, y) {
        for (var i = 0; i < tabRow.children.length; i++) {
            var t = tabRow.children[i];
            if (t.objectName !== "tabButton") continue;
            var p = item.mapToItem(t, x, y);
            if (p.x >= 0 && p.x < t.width && p.y >= -6 && p.y < t.height + 6) return t.tabId;
        }
        return "";
    }
    x: record.x; y: record.y; width: record.width; height: record.height
    // A sector being dragged stays on top (e.g. over the one it will be stacked into).
    z: titleMouse.pressed && titleMouse.moved ? 100 : 0
    // Over a sector it would be stacked into: see-through, so that sector's highlight shows.
    opacity: z > 0 && canvas && canvas.tabDropTarget !== undefined && canvas.tabDropTarget.length > 0 ? 0.45 : 1
    clip: true
    onEdgeChanged: { shown = edge === "none"; maskChanged(); }
    onXChanged: maskChanged()
    onYChanged: maskChanged()
    onWidthChanged: maskChanged()
    onHeightChanged: maskChanged()
    onVisibleChanged: maskChanged()
    onProgressChanged: maskChanged()
    onTabLengthChanged: maskChanged()
    onThicknessChanged: maskChanged()
    onBusyChanged: {
        if(busy) { hideTimer.stop(); shown=true; }
        else if(!pointerOver) scheduleHide();
    }
    // Tabs: each tab is its own tile, so the shown tab records whether the stack is
    // open at its edge and a newly chosen tab takes that over without sliding in again.
    readonly property string stackId: tabbed && typeof record.tabHost === "string" ? record.tabHost : ""
    readonly property bool tabShown: stackId.length > 0 && record.tabHidden !== true
    property bool snapping: false
    function rememberStack() {
        if(tabShown && edge !== "none" && canvas && canvas.stackRevealed !== undefined) canvas.stackRevealed[stackId] = shown;
    }
    onShownChanged: rememberStack()
    onTabShownChanged: {
        if(!tabShown || edge === "none" || !canvas || canvas.stackRevealed === undefined) return;
        const open = canvas.stackRevealed[stackId] === true;
        if(open !== shown) { snapping = true; hideTimer.stop(); shown = open; snapping = false; }
        if(open && !pointerOver && !busy) scheduleHide();
    }
    Behavior on progress { enabled: !root.snapping; NumberAnimation { duration: root.options.animationDuration; easing.type: Easing.InOutQuad } }
    function reveal() {hideTimer.stop();shown=true;}
    function hideNow() {if(edge!=="none"&&!busy){hideTimer.stop();shown=false;}}
    function scheduleHide() {if(edge!=="none"&&!busy)hideTimer.restart();}
    function visibleRect() {
        if(!visible || record.closed)return {x:0,y:0,width:0,height:0};
        if(progress===0) return {x:Math.floor(handle.x),y:Math.floor(handle.y),width:Math.ceil(handle.width),height:Math.ceil(handle.height)};
        var w=verticalEdge ? Math.ceil(thickness+(width-thickness)*progress) : width;
        var h=!verticalEdge && edge!=="none" ? Math.ceil(thickness+(height-thickness)*progress) : height;
        return {x:edge==="right"?width-w:0,y:edge==="bottom"?height-h:0,width:w,height:h};
    }
    Timer {id:hideTimer;interval:root.options.hideDelay;onTriggered:root.hideNow()}
    Item {
        id:hitRegion
        x:root.shown||root.edge==="none"?0:handle.x
        y:root.shown||root.edge==="none"?0:handle.y
        width:root.shown||root.edge==="none"?root.width:handle.width
        height:root.shown||root.edge==="none"?root.height:handle.height
    }
    // On the fence itself, not on a sibling under the content: a child that takes
    // hover (a title-bar button) would otherwise end the hover, hide the fence and
    // remove the button, which brings the hover back — a hide/show loop.
    // Updated explicitly, not bound: revealing resizes hitRegion, which a binding
    // would re-read while it is still changing (a binding loop).
    HoverHandler {id:hover;onHoveredChanged:root.updatePointer();onPointChanged:root.updatePointer()}
    property bool pointerOver:false
    function updatePointer() {
        const p=hover.point.position;
        const over=hover.hovered&&p.x>=hitRegion.x&&p.x<hitRegion.x+hitRegion.width&&p.y>=hitRegion.y&&p.y<hitRegion.y+hitRegion.height;
        if(over===pointerOver)return;
        pointerOver=over;
        if(over)reveal();else scheduleHide();
    }
    Rectangle {
        id:body
        visible:root.progress>0
        width:root.width;height:root.height
        x:root.edge==="left"?-(width-root.thickness)*(1-root.progress):root.edge==="right"?(width-root.thickness)*(1-root.progress):0
        y:root.edge==="top"?-(height-root.thickness)*(1-root.progress):root.edge==="bottom"?(height-root.thickness)*(1-root.progress):0
        color:Qt.rgba(root.baseColor.r,root.baseColor.g,root.baseColor.b,root.record.opacity)
        radius:10
        border.width:1
        border.color:drops.containsDrag?root.themeHighlight:Qt.rgba(root.textColor.r,root.textColor.g,root.textColor.b,0.24)
        MouseArea {
            anchors.fill:parent;acceptedButtons:Qt.RightButton
            onClicked:mouse=>root.openMenu(this,mouse.x,mouse.y)
        }
        Rectangle {height:38;width:parent.width;radius:10;color:Qt.rgba(root.textColor.r,root.textColor.g,root.textColor.b,0.08)}
        // Another sector dragged over this title bar: dropping stacks it in as a tab.
        Rectangle {objectName:"tabDropHighlight";height:38;width:parent.width;radius:10;visible:root.tabDropTarget
            color:Qt.alpha(root.themeHighlight,0.35);border.width:2;border.color:root.themeHighlight}
        Item {
            id:titleBar;height:38;width:parent.width
            // Stacked sectors: one tab per sector instead of the single name.
            Row {
                id:tabRow;objectName:"tabRow"
                visible:root.tabbed;spacing:4
                readonly property real side: root.buttonsShown ? (root.centred ? buttonRow.width+8 : 8) : 8
                readonly property real room: Math.max(0,titleBar.width-side-(root.buttonsShown?buttonRow.width+8:8))
                x:root.centred?side+Math.max(0,(room-width)/2):side;anchors.verticalCenter:parent.verticalCenter
                Repeater {
                    model:root.tabbed?root.record.tabs:[]
                    delegate:Rectangle {
                        required property var modelData
                        objectName:"tabButton"
                        property string tabId:modelData.id
                        readonly property bool current:modelData.active===true
                        height:28;radius:6
                        width:Math.min(tabLabel.implicitWidth+20,Math.max(48,(tabRow.room-tabRow.spacing*(root.record.tabs.length-1))/root.record.tabs.length))
                        color:current?Qt.rgba(root.textColor.r,root.textColor.g,root.textColor.b,0.18):"transparent"
                        border.width:1;border.color:Qt.rgba(root.textColor.r,root.textColor.g,root.textColor.b,current?0.35:0.15)
                        Text {id:tabLabel;anchors.centerIn:parent;width:Math.min(implicitWidth,parent.width-12);elide:Text.ElideRight
                            text:modelData.title;color:root.textColor;font.bold:parent.current;opacity:parent.current?1:0.75}
                    }
                }
            }
            Text {
                objectName:"titleText"
                visible:!root.tabbed
                // Centred: equal margins on both sides, wide enough to clear the buttons.
                readonly property real side: root.buttonsShown ? (root.centred ? buttonRow.width+8 : 12) : 12
                x:side;anchors.verticalCenter:parent.verticalCenter
                width:Math.max(0,parent.width-side-(root.buttonsShown?buttonRow.width+8:12))
                horizontalAlignment:root.centred?Text.AlignHCenter:Text.AlignLeft
                text:root.record.title;elide:Text.ElideRight;color:root.textColor;font.bold:true
            }
            MouseArea {
                id:titleMouse
                width:root.buttonsShown?Math.max(16,parent.width-128):parent.width;height:parent.height
                acceptedButtons:Qt.LeftButton|Qt.RightButton;preventStealing:true
                cursorShape:root.record.locked?Qt.ArrowCursor:Qt.SizeAllCursor
                property point origin
                property real startX
                property real startY
                property bool moved:false
                onPressed:mouse=>{origin=mapToItem(root.canvas,mouse.x,mouse.y);startX=root.x;startY=root.y;moved=false;}
                onPositionChanged:mouse=>{
                    if(!pressed||root.record.locked||!(pressedButtons&Qt.LeftButton))return;
                    var p=mapToItem(root.canvas,mouse.x,mouse.y);
                    if(Math.abs(p.x-origin.x)+Math.abs(p.y-origin.y)<4&&!moved)return;
                    moved=true;root.backend.moveFence(root.record.id,startX+p.x-origin.x,startY+p.y-origin.y,false);
                    // Over another sector's title bar? Dropping there stacks this one in as a tab.
                    root.canvas.tabDropTarget=root.backend.tabTargetAt?root.backend.tabTargetAt(root.record.screen,p.x,p.y,root.record.id):"";
                }
                onReleased:mouse=>{
                    const target=root.canvas.tabDropTarget||"";root.canvas.tabDropTarget="";
                    if(moved&&!root.record.locked&&target.length)root.backend.AddTab(target,root.record.id);
                    else if(moved&&!root.record.locked)root.backend.moveFence(root.record.id,root.x,root.y,true);
                    else if(mouse.button===Qt.RightButton){const t=root.tabAt(titleMouse,mouse.x,mouse.y);root.openMenuFor(t||root.record.id,titleMouse,mouse.x,mouse.y);}
                    else if(root.tabbed){const t=root.tabAt(titleMouse,mouse.x,mouse.y);if(t&&t!==root.record.id)root.backend.SetActiveTab(t);}
                }
                onCanceled:root.canvas.tabDropTarget=""
                onDoubleClicked:mouse=>{if(mouse.button===Qt.LeftButton)root.backend.openFenceSettings(root.record.id);}
            }
            Row {
                id:buttonRow
                objectName:"titleButtons"
                visible:root.buttonsShown
                anchors.right:parent.right;anchors.rightMargin:4;height:parent.height
                QQC.ToolButton {width:30;height:36;icon.name:root.record.locked?"object-locked":"object-unlocked";Accessible.name:root.record.locked?"Unlock fence":"Lock fence";onClicked:root.backend.Lock(root.record.id,!root.record.locked);QQC.ToolTip.visible:hovered;QQC.ToolTip.text:Accessible.name}
                QQC.ToolButton {width:30;height:36;icon.name:root.record.rolledUp?"arrow-down":"arrow-up";Accessible.name:root.record.rolledUp?"Expand fence":"Roll up fence";onClicked:root.backend.RollUp(root.record.id,!root.record.rolledUp);QQC.ToolTip.visible:hovered;QQC.ToolTip.text:Accessible.name}
                QQC.ToolButton {width:30;height:36;icon.name:"configure";Accessible.name:"Fence settings";onClicked:root.backend.openFenceSettings(root.record.id);QQC.ToolTip.visible:hovered;QQC.ToolTip.text:Accessible.name}
                QQC.ToolButton {width:30;height:36;icon.name:"window-close";Accessible.name:"Close fence (keep files)";onClicked:root.backend.CloseFence(root.record.id);QQC.ToolTip.visible:hovered;QQC.ToolTip.text:Accessible.name}
            }
        }
        Row {
            // Path bar for folder fences: Back, then "Tools › Sub", each part clickable.
            id:pathBar
            objectName:"pathBar"
            visible:root.isFolder&&!root.record.rolledUp
            x:6;y:40;height:visible?26:0;width:parent.width-12;spacing:2
            QQC.ToolButton {
                objectName:"pathBack"
                width:26;height:26;icon.name:"go-up";enabled:root.crumbs.length>1
                Accessible.name:"Up one folder";QQC.ToolTip.visible:hovered;QQC.ToolTip.text:Accessible.name
                onClicked:root.backend.FolderUp(root.record.id)
            }
            Repeater {
                objectName:"crumbRepeater"
                model:root.crumbs
                delegate:Row {
                    required property var modelData
                    required property int index
                    height:26
                    Text {visible:index>0;text:" › ";color:root.textColor;opacity:0.6;anchors.verticalCenter:parent.verticalCenter}
                    Text {
                        text:modelData.name;color:root.textColor;anchors.verticalCenter:parent.verticalCenter
                        font.bold:index===root.crumbs.length-1;elide:Text.ElideMiddle
                        width:Math.min(implicitWidth,Math.max(40,(pathBar.width-30)/Math.max(1,root.crumbs.length)-14))
                        MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:root.backend.BrowseFolder(root.record.id,modelData.url)}
                    }
                }
            }
        }
        Flickable {
            id:scroll
            objectName:"itemScroll"
            x:8;y:pathBar.visible?70:44;width:parent.width-16;height:Math.max(0,parent.height-y-10)
            visible:!root.record.rolledUp
            clip:true;contentWidth:width;contentHeight:flow.height
            boundsBehavior:Flickable.StopAtBounds
            QQC.ScrollBar.vertical:QQC.ScrollBar {}
            Flow {
                id:flow;width:scroll.width;spacing:4
                Repeater {
                    id:itemRepeater;objectName:"itemRepeater"
                    model:root.record.items
                    delegate:Item {
                        id:iconTile
                        objectName:"itemTile"
                        required property var modelData
                        required property int index
                        width:root.cellWidth;height:root.iconPx+12+label.implicitHeight
                        readonly property bool selected:root.activeFocus&&root.selectedUrl===modelData.url
                        // Same hover/selection look as desktop icons (Folder View's FolderItemDelegate).
                        PlasmaExtras.Highlight {objectName:"itemHighlight";anchors.fill:parent;visible:itemMouse.containsMouse||iconTile.selected;hovered:itemMouse.containsMouse;pressed:iconTile.selected;active:Window.active}
                        // Plain icon until (and unless) KDE's preview plugins draw a thumbnail.
                        Kirigami.Icon {objectName:"itemIcon";anchors.horizontalCenter:parent.horizontalCenter;y:4;width:root.iconPx;height:width;visible:!preview.shown;source:iconTile.modelData.exists?iconTile.modelData.icon:"dialog-warning"}
                        Image {
                            id:preview;objectName:"itemPreview"
                            anchors.horizontalCenter:parent.horizontalCenter;y:4;width:root.iconPx;height:width
                            asynchronous:true;cache:true;fillMode:Image.PreserveAspectFit;smooth:true
                            sourceSize:Qt.size(width*Screen.devicePixelRatio,height*Screen.devicePixelRatio)
                            source:root.showPreviews&&iconTile.modelData.preview===true?"image://sectorpreview/"+iconTile.modelData.url+"?"+(iconTile.modelData.modified||0):""
                            readonly property bool shown:status===Image.Ready&&implicitWidth>1 // 1x1 = nothing to preview
                            visible:shown
                        }
                        Text {id:label;x:3;y:root.iconPx+8;width:parent.width-6;text:iconTile.modelData.name;horizontalAlignment:Text.AlignHCenter;wrapMode:Text.WrapAtWordBoundaryOrAnywhere;maximumLineCount:2;elide:Text.ElideRight;color:iconTile.modelData.exists?root.textColor:"#ff9a88"}
                        MouseArea {
                            id:itemMouse;anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton;hoverEnabled:true
                            objectName:"fenceItemMouse"
                            property point pressOrigin
                            property bool dragStarted:false
                            preventStealing:!root.record.locked
                            onPressed:mouse=>{pressOrigin=Qt.point(mouse.x,mouse.y);dragStarted=false;root.selectIndex(iconTile.index);}
                            onPositionChanged:mouse=>{
                                if(!pressed||dragStarted||root.record.locked||!(pressedButtons&Qt.LeftButton))return;
                                if(Math.abs(mouse.x-pressOrigin.x)+Math.abs(mouse.y-pressOrigin.y)<Qt.styleHints.startDragDistance)return;
                                dragStarted=true;
                                if(root.isFolder)root.backend.startFolderItemDrag(root.record.id,iconTile.modelData.url);
                                else root.backend.startItemDrag(root.record.id,iconTile.modelData.url);
                            }
                            onClicked:mouse=>{
                                if(mouse.button!==Qt.RightButton)return;
                                if(root.isFolder){var p=mapToGlobal(mouse.x,mouse.y);root.backend.folderItemMenu(root.record.id,iconTile.modelData.url,p.x,p.y);}
                                else root.backend.itemMenu(root.record.id,iconTile.modelData.url);
                            }
                            onDoubleClicked:mouse=>{if(mouse.button===Qt.LeftButton&&!dragStarted){
                                if(root.isFolder)root.backend.activateItem(root.record.id,iconTile.modelData.url);
                                else if(iconTile.modelData.exists)root.backend.openItem(iconTile.modelData.url);
                                else root.backend.itemMenu(root.record.id,iconTile.modelData.url);
                            }}
                        }
                        QQC.ToolTip.visible:itemMouse.containsMouse
                        QQC.ToolTip.delay:700
                        QQC.ToolTip.text:(iconTile.modelData.exists?"":"Missing target — right-click to repair\n")+iconTile.modelData.url
                    }
                }
            }
        }
        Text {objectName:"emptyMessage";x:scroll.x;y:scroll.y;width:scroll.width;height:scroll.height;visible:!root.record.rolledUp&&root.record.items.length===0
            text:!root.isFolder?"Drop files, folders or launchers\n\nReferences only · originals stay put"
                :root.record.folderMissing?"The folder "+decodeURIComponent(root.record.folder.replace("file://",""))+" does not exist."
                :"This folder is empty";color:root.textColor;opacity:0.7;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter;wrapMode:Text.WordWrap}
        Text {anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:3;text:"◢";color:root.textColor;opacity:0.6;visible:!root.record.locked&&!root.record.rolledUp&&(root.buttonsShown||root.pointerOver)}
        MouseArea {
            id:resizeMouse;width:22;height:22;anchors.right:parent.right;anchors.bottom:parent.bottom
            enabled:!root.record.locked&&!root.record.rolledUp;cursorShape:Qt.SizeFDiagCursor;preventStealing:true
            property point origin
            property real startWidth
            property real startHeight
            onPressed:mouse=>{origin=mapToItem(root.canvas,mouse.x,mouse.y);startWidth=root.width;startHeight=root.height;}
            onPositionChanged:mouse=>{if(pressed){var p=mapToItem(root.canvas,mouse.x,mouse.y);root.backend.resizeFence(root.record.id,startWidth+p.x-origin.x,startHeight+p.y-origin.y);}}
        }
    }
    Rectangle {
        id:handle
        objectName:"edgeHandle"
        visible:root.edge!=="none"&&root.progress<1
        x:root.edge==="right"?root.width-root.thickness:root.verticalEdge?0:(root.width-root.tabLength)/2
        y:root.edge==="bottom"?root.height-root.thickness:root.verticalEdge?(root.height-root.tabLength)/2:0
        width:root.verticalEdge?root.thickness:root.tabLength
        height:root.verticalEdge?root.tabLength:root.thickness
        // Only the bar fades with "opacity while hidden"; the name stays readable.
        readonly property real barAlpha: root.record.hiddenOpacity === undefined ? 1 : root.record.hiddenOpacity
        color:Qt.alpha(root.themeHighlight,barAlpha);radius:3;opacity:1-root.progress
        TapHandler {onTapped:root.reveal()}
        QQC.ToolTip.text:root.record.title
        Text {
            objectName:"handleTitle"
            visible:root.titleTab
            anchors.centerIn:parent
            width:Math.max(0,root.tabLength-16);horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight
            rotation:root.edge==="left"?90:root.edge==="right"?-90:0
            opacity:root.record.hiddenTitleOpacity===undefined?1:root.record.hiddenTitleOpacity
            text:root.record.title;font.bold:true;color:root.themeHighlightedText
        }
    }
    property var incomingUrls: []
    property string incomingToken: ""
    function safeAction(d) {return (d.supportedActions&Qt.LinkAction)?Qt.LinkAction:(d.supportedActions&Qt.CopyAction)?Qt.CopyAction:Qt.IgnoreAction;}
    function acceptDrag(drag) {
        incomingUrls=[];incomingToken="";
        var action=safeAction(drag);
        if(record.locked||action===Qt.IgnoreAction){drag.accepted=false;return;}
        var formats=drag.formats || [];
        if(formats.indexOf("application/x-sector-fence-item")!==-1&&!isFolder) {
            var token=String(drag.getDataAsString("application/x-sector-fence-item"));
            if(!token.length||token.length>1024){drag.accepted=false;return;}
            incomingToken=token;reveal();drag.accept(action);return;
        }
        // Resolve the Wayland portal offer while the drag is still active.
        // Reading it at drop time can race transfer teardown and return a token, not URLs.
        var offered;
        if(formats.indexOf("application/x-sector-desktop-entry-urls")!==-1) {
            try {offered=JSON.parse(String(drag.getDataAsString("application/x-sector-desktop-entry-urls")));}
            catch(error){drag.accepted=false;return;}
            if(!Array.isArray(offered)||!offered.length||offered.some(function(u){return typeof u!=="string"||!u.length;})){drag.accepted=false;return;}
        } else {
            if(!drag.hasUrls){drag.accepted=false;return;}
            offered=drag.urls;
            // From the desktop, KDE's own list names the dragged entry (a link
            // itself, not the file it points to); prefer it.
            if(formats.indexOf("application/x-kde4-urilist")!==-1) {
                var plain=[];for(var j=0;j<offered.length;j++)plain.push(offered[j].toString());
                offered=backend.droppedUrls(String(drag.getDataAsString("application/x-kde4-urilist")),plain);
            }
        }
        var urls=[];for(var i=0;i<offered.length;i++)urls.push(offered[i].toString());
        incomingUrls=urls;
        if(!urls.length){drag.accepted=false;return;}
        // Folder fences: never let the source delete anything; the menu decides.
        if(isFolder)action=(drag.supportedActions&Qt.CopyAction)?Qt.CopyAction:action;
        reveal();drag.accept(action);
    }
    function cancelDrag() {incomingUrls=[];incomingToken="";scheduleHide();}
    function completeDrop(drop) {
        var urls=incomingUrls,token=incomingToken;incomingUrls=[];incomingToken="";
        var action=safeAction(drop);
        if(record.locked||(!urls.length&&!token.length)||action===Qt.IgnoreAction){drop.accepted=false;return;}
        if(isFolder) {
            dropChooser.ask(urls,drop.x||width/2,drop.y||height/2);
            drop.accept((drop.supportedActions&Qt.CopyAction)?Qt.CopyAction:action);return;
        }
        var count=token.length ? (backend.TransferDraggedItem(token,record.id)?1:0) : backend.AddUrls(record.id,urls);
        if(count>0)drop.accept(action);else drop.accepted=false;
    }
    DropArea {
        id:drops;anchors.fill:parent;enabled:!root.record.locked
        onEntered:drag=>root.acceptDrag(drag)
        onExited:root.cancelDrag()
        onDropped:drop=>root.completeDrop(drop)
    }
    // Move / Copy / Link / Cancel for drops on a folder fence, drawn in the fence:
    // a Wayland popup menu can't open before the fence has had input of its own.
    MouseArea {
        anchors.fill:parent;visible:dropChooser.visible;acceptedButtons:Qt.AllButtons
        onPressed:dropChooser.close()
    }
    FocusScope {
        id:dropChooser
        objectName:"dropChooser"
        visible:false
        property var urls:[]
        width:choices.implicitWidth+12;height:choices.implicitHeight+12
        function ask(list,px,py) {
            urls=list;
            x=Math.max(4,Math.min(px,root.width-width-4));y=Math.max(4,Math.min(py,root.height-height-4));
            visible=true;forceActiveFocus();
        }
        function choose(action) {var list=urls;close();if(action)root.backend.folderTransfer(root.record.id,list,action);}
        function close() {visible=false;urls=[];scheduleHide();}
        Keys.onEscapePressed:close()
        Rectangle {
            anchors.fill:parent;radius:6
            color:root.themeBackground;border.color:Qt.rgba(root.textColor.r,root.textColor.g,root.textColor.b,0.25)
        }
        Column {
            id:choices;x:6;y:6
            Repeater {
                model:[{name:"dropMove",icon:"go-jump",text:"Move Here",action:"move"},
                       {name:"dropCopy",icon:"edit-copy",text:"Copy Here",action:"copy"},
                       {name:"dropLink",icon:"edit-link",text:"Link Here",action:"link"},
                       {name:"dropCancel",icon:"process-stop",text:"Cancel",action:""}]
                QQC.ItemDelegate {
                    required property var modelData
                    objectName:modelData.name;width:Math.max(150,implicitWidth)
                    icon.name:modelData.icon;text:modelData.text
                    onClicked:dropChooser.choose(modelData.action)
                }
            }
        }
    }
}
