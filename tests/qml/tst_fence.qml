import QtQuick
import QtTest
import org.kde.kirigami as Kirigami
import "../../src/qml" as Fences
TestCase {
 id: test
 name: "FenceInteraction"
 width: 640; height: 500; visible: true; when: windowShown
 property string tabDropTarget: ""   // the canvas role (Desktop.qml)
 property var stackRevealed: ({})    // ditto
 property var fake: ({
   settings: {hideDelay:80,animationDuration:30,handleThickness:8,handleLength:80,iconSize:48},
   record: function(id) { return {}; },
   moveFence: function() {}, resizeFence: function() {},
   CloseFence: function() {}, RollUp: function() {}, Lock: function() {},
   openFenceSettings: function() {}
 })
 Component { id: factory; Fences.FenceTile {} }
 // Stands in for the helper window after the desktop takes focus (inactive palette).
 Item { id: inactiveWindow; Kirigami.Theme.colorGroup: Kirigami.Theme.Inactive; Kirigami.Theme.inherit: false }
 Rectangle { id: activeRef; Kirigami.Theme.colorGroup: Kirigami.Theme.Active; Kirigami.Theme.inherit: false; color: Kirigami.Theme.highlightColor }
 Rectangle { id: inactiveRef; Kirigami.Theme.colorGroup: Kirigami.Theme.Inactive; Kirigami.Theme.inherit: false; color: Kirigami.Theme.highlightColor }
 function make(edge) {
   return createTemporaryObject(factory,test,{backend:fake,canvas:test,record:({id:"one",title:"Test",x:0,y:0,width:320,height:256,dock:edge,locked:false,rolledUp:false,closed:false,followTheme:true,color:"#30343b",opacity:0.8,busy:false,iconSize:48,items:[]})});
 }
 function test_collapsedHandle_data() { return [{tag:"left",edge:"left",x:0,y:88,w:8,h:80},{tag:"right",edge:"right",x:312,y:88,w:8,h:80},{tag:"top",edge:"top",x:120,y:0,w:80,h:8},{tag:"bottom",edge:"bottom",x:120,y:248,w:80,h:8}]; }
 function test_collapsedHandle(d) {
   var f=make(d.edge);verify(f!==null);mouseMove(test,500,400);f.hideNow();wait(100);
   var r=f.visibleRect();compare(r.x,d.x);compare(r.y,d.y);compare(r.width,d.w);compare(r.height,d.h);
 }
 function test_dragUrlsResolvedBeforeDrop() {
   var f=make("left");var saved=[];var reads=0;var live=true;
   f.backend=({settings:fake.settings,AddUrls:function(id,urls){saved=urls.slice();return urls.length;}});
   var event={hasUrls:true,supportedActions:Qt.CopyAction,accepted:true,accept:function(){}};
   Object.defineProperty(event,"urls",{get:function(){reads++;return live?["file:///tmp/reference.txt"]:["expired-portal-token"];}});
   compare(typeof f.acceptDrag,"function");
   f.acceptDrag(event);
   var enterReads=reads;verify(enterReads>0);
   live=false;
   f.completeDrop(event);
   compare(saved.length,1);compare(saved[0],"file:///tmp/reference.txt");
   compare(reads,enterReads);
 }
 function test_cancelledDragCannotReuseUrls() {
   var f=make("left");var calls=0;
   f.backend=({settings:fake.settings,AddUrls:function(){calls++;return 1;}});
   var event={hasUrls:true,supportedActions:Qt.CopyAction,urls:["file:///tmp/reference.txt"],accept:function(){}};
   f.acceptDrag(event);f.cancelDrag();f.completeDrop(event);
   compare(calls,0);compare(event.accepted,false);
 }
 function test_moveOnlyDragRejectedWithoutResolvingUrls() {
   var f=make("left");var reads=0;
   var event={hasUrls:true,supportedActions:Qt.MoveAction,accept:function(){}};
   Object.defineProperty(event,"urls",{get:function(){reads++;return ["file:///tmp/reference.txt"];}});
   f.acceptDrag(event);compare(event.accepted,false);compare(reads,0);
 }
 function test_dropSnapshotConsumedOnce() {
   var f=make("left");var calls=0;var accepted=Qt.IgnoreAction;
   f.backend=({settings:fake.settings,AddUrls:function(){calls++;return 1;}});
   var event={hasUrls:true,supportedActions:Qt.CopyAction|Qt.LinkAction,urls:["file:///tmp/reference.txt"],accept:function(action){accepted=action;}};
   f.acceptDrag(event);f.completeDrop(event);f.completeDrop(event);
   compare(calls,1);compare(accepted,Qt.LinkAction);
 }
 function test_lockDuringDragRejectsDrop() {
   var f=make("left");var calls=0;
   f.backend=({settings:fake.settings,AddUrls:function(){calls++;return 1;}});
   var event={hasUrls:true,supportedActions:Qt.CopyAction,urls:["file:///tmp/reference.txt"],accept:function(){}};
   f.acceptDrag(event);f.record.locked=true;f.completeDrop(event);
   compare(calls,0);compare(event.accepted,false);
 }
 function test_hoverGrace() {
   var f=make("left");mouseMove(test,500,400);f.hideNow();wait(100);
   mouseMove(f,4,120);tryCompare(f,"shown",true);
   mouseMove(f,100,100);wait(150);compare(f.shown,true);
   mouseMove(test,500,400);wait(20);compare(f.shown,true);tryCompare(f,"shown",false);
 }
 function test_nativeEntryIdentityBeatsLauncherTarget() {
   var f=make("none"),saved=[];
   f.backend=({settings:fake.settings,AddUrls:function(id,urls){saved=urls;return urls.length;}});
   var event={hasUrls:true,supportedActions:Qt.LinkAction,urls:["file:///usr/share/applications/app.desktop"],
     formats:["application/x-sector-desktop-entry-urls"],getDataAsString:function(){return '["file:///home/test/Desktop/My%20App.desktop"]';},accept:function(){}};
   f.acceptDrag(event);event.getDataAsString=function(){throw new Error("Offer expired");};f.completeDrop(event);
   compare(saved,["file:///home/test/Desktop/My%20App.desktop"]);
 }
 function test_fenceTransferUsesTokenNotAddReference() {
   var f=make("none"),calls=0,adds=0;
   f.backend=({settings:fake.settings,TransferDraggedItem:function(token,id){compare(token,"token-one");compare(id,"one");calls++;return true;},AddUrls:function(){adds++;return 1;}});
   var event={hasUrls:true,supportedActions:Qt.CopyAction,formats:["application/x-sector-fence-item"],
     getDataAsString:function(){return "token-one";},accept:function(){}};
   Object.defineProperty(event,"urls",{get:function(){throw new Error("Token transfer must not resolve file URLs");}});
   f.acceptDrag(event);event.getDataAsString=function(){throw new Error("Offer expired");};f.completeDrop(event);f.completeDrop(event);
   compare(calls,1);compare(adds,0);
 }
 function test_cancelledTransferCannotReuseToken() {
   var f=make("none"),calls=0;
   f.backend=({settings:fake.settings,TransferDraggedItem:function(){calls++;return true;}});
   var event={hasUrls:true,supportedActions:Qt.LinkAction,formats:["application/x-sector-fence-item"],getDataAsString:function(){return "token-one";},accept:function(){}};
   f.acceptDrag(event);f.cancelDrag();f.completeDrop(event);compare(calls,0);compare(event.accepted,false);
 }
 function test_malformedNativeOfferNeverFallsBack() {
   var f=make("none"),adds=0;
   f.backend=({settings:fake.settings,AddUrls:function(){adds++;return 1;}});
   for(var payload of ["not-json",'{}','[12]','[]']) {
     var event={hasUrls:true,supportedActions:Qt.CopyAction,urls:["file:///outside/target"],
       formats:["application/x-sector-desktop-entry-urls"],getDataAsString:function(){return payload;},accept:function(){}};
     f.acceptDrag(event);f.completeDrop(event);compare(event.accepted,false);
   }
   compare(adds,0);
 }
 function test_pointerDragStartsOnceAndHonorsLock() {
   var f=make("none"),calls=0;
   f.backend=({settings:fake.settings,startItemDrag:function(id,url){compare(id,"one");compare(url,"file:///home/test/Desktop/item.txt");calls++;}});
   f.record=Object.assign({},f.record,{items:[{name:"item.txt",url:"file:///home/test/Desktop/item.txt",icon:"text-plain",exists:true}]});
   wait(50);
   var area=findChild(f,"fenceItemMouse");verify(area!==null);
   mousePress(area,15,15);mouseMove(area,45,15);mouseMove(area,60,15);mouseRelease(area,60,15);
   compare(calls,1);
   f.record=Object.assign({},f.record,{locked:true});wait(50);
   area=findChild(f,"fenceItemMouse");verify(area!==null);
   mousePress(area,15,15);mouseMove(area,60,15);mouseRelease(area,60,15);compare(calls,1);
 }
 function test_keyboardNavigationAndRename() {
   var f=make("none"),opened="",renamed="",entries=[];
   for(var i=0;i<5;i++)entries.push({name:"Item "+i,url:"file:///fixture/"+i,icon:"text-plain",exists:true});
   f.backend=({settings:fake.settings,openItem:function(url){opened=url;},
     renameItemDialog:function(id,url){compare(id,"one");renamed=url;}});
   f.record=Object.assign({},f.record,{items:entries});wait(50);
   var area=findChild(f,"fenceItemMouse");verify(area!==null);mouseClick(area,15,15);
   compare(f.selectedUrl,entries[0].url);verify(f.activeFocus);
   keyClick(Qt.Key_Right);compare(f.selectedUrl,entries[1].url);
   keyClick(Qt.Key_Down);compare(f.selectedUrl,entries[4].url);
   keyClick(Qt.Key_Left);compare(f.selectedUrl,entries[3].url);
   keyClick(Qt.Key_Up);compare(f.selectedUrl,entries[0].url);
   keyClick(Qt.Key_Return);compare(opened,entries[0].url);
   keyClick(Qt.Key_F2);compare(renamed,entries[0].url);
   f.record=Object.assign({},f.record,{items:entries.slice()});wait(50);
   keyClick(Qt.Key_Right);compare(f.selectedUrl,entries[1].url);
   renamed="";f.record=Object.assign({},f.record,{locked:true});wait(50);
   keyClick(Qt.Key_F2);compare(renamed,"");
   keyClick(Qt.Key_Escape);compare(f.selectedUrl,"");verify(!f.activeFocus);
 }
 function test_hiddenBarKeepsThemeColourWhenInactive() {
   var f=createTemporaryObject(factory,inactiveWindow,{backend:fake,canvas:test,record:({id:"one",title:"Test",x:0,y:0,width:320,height:256,dock:"top",locked:false,rolledUp:false,closed:false,followTheme:true,color:"#30343b",opacity:0.8,busy:false,iconSize:48,items:[]})});
   mouseMove(test,500,400);f.hideNow();wait(100);
   var bar=findChild(f,"edgeHandle");
   compare(Qt.rgba(bar.color.r,bar.color.g,bar.color.b,1),activeRef.color);  // not the inactive (faded) highlight
   f.backend=({settings:fake.settings,themeColors:{highlight:"#5fb3c7",highlightedText:"#0c1416",background:"#202326",text:"#fcfcfc"}});wait(50);
   compare(Qt.rgba(bar.color.r,bar.color.g,bar.color.b,1),Qt.color("#5fb3c7"));  // helper's active colours win (live KDE theme)
   compare(findChild(f,"handleTitle").color,Qt.color("#0c1416"));
   compare(f.textColor,Qt.color("#fcfcfc"));
   // Optional setting: follow KDE's inactive-window colours instead (theme colours no longer pinned).
   f.backend=({settings:Object.assign({},fake.settings,{dimWhenUnfocused:true}),themeColors:{highlight:"#5fb3c7",highlightedText:"#0c1416",background:"#202326",text:"#fcfcfc"}});wait(50);
   verify(Qt.rgba(bar.color.r,bar.color.g,bar.color.b,1)!==Qt.color("#5fb3c7"));
   compare(Qt.rgba(bar.color.r,bar.color.g,bar.color.b,1),f.Window.active?activeRef.color:inactiveRef.color);
 }
 function test_previewsLikeDolphin() {
   var f=make("none");
   f.backend=({settings:Object.assign({},fake.settings,{showPreviews:true})});
   f.record=Object.assign({},f.record,{items:[
     {name:"Pics",url:"file:///fixture/Pics",icon:"folder",exists:true,directory:true,preview:true,modified:42},
     {name:"Konsole",url:"file:///fixture/konsole.desktop",icon:"utilities-terminal",exists:true,preview:false,modified:7}]});wait(50);
   var previews=[],icons=[];
   for(var i=0;i<2;i++){var t=findChild(f,"itemRepeater").itemAt(i);
     for(var c=0;c<t.children.length;c++){if(t.children[c].objectName==="itemPreview")previews.push(t.children[c]);if(t.children[c].objectName==="itemIcon")icons.push(t.children[c]);}}
   compare(previews.length,2);
   compare(String(previews[0].source),"image://sectorpreview/file:///fixture/Pics?42");   // modified time: redrawn when it changes
   compare(String(previews[1].source),"");                                                 // launchers keep their own icon
   tryVerify(function(){return previews[0].status!==Image.Loading;},2000);
   verify(icons[0].visible);                                    // no preview available here: plain icon stays
   verify(!previews[0].visible);
   f.backend=({settings:Object.assign({},fake.settings,{showPreviews:false})});wait(50);
   compare(String(previews[0].source),"");                                                 // setting off
   f.backend=({settings:fake.settings});wait(50);
   compare(String(previews[0].source),"image://sectorpreview/file:///fixture/Pics?42");   // on by default
 }
 function test_tabsShowSwitchAndStack() {
   var f=make("none"),active=[],stacked=[],menus=[],moves=[];
   f.backend=({settings:fake.settings,moveFence:function(id,x,y,done){moves.push(done);},
     SetActiveTab:function(id){active.push(id);},AddTab:function(target,id){stacked.push([target,id]);},
     fenceMenu:function(id){menus.push(id);},
     tabTargetAt:function(screen,x,y,id){return y<60&&x>400?"two":"";}});
   compare(findChild(f,"tabRow").visible,false);                 // a lone sector shows its name
   f.record=Object.assign({},f.record,{tabs:[{id:"one",title:"Work",active:true},{id:"two",title:"Games",active:false}]});wait(50);
   verify(findChild(f,"tabRow").visible);verify(!findChild(f,"titleText").visible);
   var buttons=[];var row=findChild(f,"tabRow");
   for(var i=0;i<row.children.length;i++)if(row.children[i].objectName==="tabButton")buttons.push(row.children[i]);
   compare(buttons.length,2);compare(buttons[0].current,true);
   // Click the other tab: switch.
   var title=findChild(f,"titleText").parent;
   var p=buttons[1].mapToItem(test,buttons[1].width/2,buttons[1].height/2);
   mouseClick(test,p.x,p.y);
   compare(active,["two"]);
   p=buttons[0].mapToItem(test,buttons[0].width/2,buttons[0].height/2);
   mouseClick(test,p.x,p.y);
   compare(active,["two"]);                                      // the shown tab: nothing to do
   // Right-click a tab: that tab's menu.
   p=buttons[1].mapToItem(test,buttons[1].width/2,buttons[1].height/2);
   mouseClick(test,p.x,p.y,Qt.RightButton);
   compare(menus,["two"]);
   // Drag the title bar over another sector's title bar: highlighted target, drop = stack.
   mousePress(test,20,18);mouseMove(test,200,18);mouseMove(test,450,20);
   compare(test.tabDropTarget,"two");
   compare(f.z,100);                                             // dragged sector drawn on top
   verify(f.opacity<0.5);                                        // see-through over a drop target
   mouseRelease(test,450,20);
   compare(f.z,0);compare(f.opacity,1);
   compare(stacked,[["two","one"]]);compare(test.tabDropTarget,"");
   verify(moves.indexOf(true)<0);                                // no ordinary move on a stack drop
   // Elsewhere: an ordinary move.
   mousePress(test,20,18);mouseMove(test,60,200);mouseRelease(test,60,200);
   compare(stacked.length,1);verify(moves.indexOf(true)>=0);
 }
 function test_tabSwitchKeepsDockedStackOpen() {
   // Each tab is its own tile; the newly shown one must not slide in again from the edge.
   test.stackRevealed={};
   var tabs=[{id:"one",title:"Work",active:true},{id:"two",title:"Games",active:false}];
   var f1=make("top");f1.record=Object.assign({},f1.record,{tabs:tabs,tabHost:"one",tabHidden:false});
   var f2=make("top");f2.record=Object.assign({},f2.record,{id:"two",tabs:tabs,tabHost:"one",tabHidden:true});
   f1.reveal();tryCompare(f1,"progress",1);
   compare(f2.progress,0);
   var switched=[{id:"one",title:"Work",active:false},{id:"two",title:"Games",active:true}];
   f1.record=Object.assign({},f1.record,{tabs:switched,tabHidden:true});
   f2.record=Object.assign({},f2.record,{tabs:switched,tabHidden:false});
   compare(f2.shown,true);compare(f2.progress,1);              // fully open at once, no slide
   // A stack hidden at its edge stays hidden when its tab changes.
   f2.hideNow();tryCompare(f2,"progress",0);
   f1.record=Object.assign({},f1.record,{tabs:tabs,tabHidden:false});
   f2.record=Object.assign({},f2.record,{tabs:tabs,tabHidden:true});
   compare(f1.shown,false);compare(f1.progress,0);
   test.stackRevealed={};
 }
 function test_desktopSwitchDropsSelectionAndHides() {
   var f=make("top"),entries=[{name:"Item",url:"file:///fixture/0",icon:"text-plain",exists:true}];
   f.record=Object.assign({},f.record,{items:entries});
   f.reveal();tryCompare(f,"progress",1);
   f.selectIndex(0);verify(f.busy);                         // a selection holds it open (keyboard use)
   mouseMove(test,600,480);f.pointerOver=false;
   f.desktopSwitched();
   compare(f.selectedUrl,"");verify(!f.activeFocus);verify(!f.busy);
   compare(f.shown,false);                                   // at once, no hide delay
   tryCompare(f,"progress",0);
 }
 function test_tabDropHighlight() {
   var f=make("none");
   verify(!findChild(f,"tabDropHighlight").visible);
   test.tabDropTarget="one";wait(20);
   verify(findChild(f,"tabDropHighlight").visible);
   test.tabDropTarget="";
 }
 function test_selectionUsesDesktopHighlight() {
   var f=make("none"),entries=[];
   for(var i=0;i<2;i++)entries.push({name:"Item "+i,url:"file:///fixture/"+i,icon:"text-plain",exists:true});
   f.record=Object.assign({},f.record,{items:entries});wait(50);
   var area=findChild(f,"fenceItemMouse");mouseClick(area,15,15);
   var h=findChild(f,"itemHighlight");verify(h!==null);
   verify(h.visible);verify(h.pressed);                    // Plasma viewitem "selected", as on the desktop
   compare(h.children[0].imagePath,"widgets/viewitem");
   verify(h.children[0].hasElementPrefix("selected"));   // Plasma theme actually loaded (else nothing is drawn)
   keyClick(Qt.Key_Escape);verify(!h.pressed);
 }
 function test_missingTargetOffersRepair() {
   var f=make("none"),menus=0,opens=0,renames=0;
   f.backend=({settings:fake.settings,itemMenu:function(){menus++;},openItem:function(){opens++;},renameItemDialog:function(){renames++;}});
   f.record=Object.assign({},f.record,{items:[{name:"Missing",url:"file:///fixture/gone",icon:"text-plain",exists:false}]});wait(50);
   var area=findChild(f,"fenceItemMouse");mouseDoubleClickSequence(area,15,15);
   compare(menus,1);compare(opens,0);
   keyClick(Qt.Key_Return);compare(menus,2);
   keyClick(Qt.Key_F2);compare(renames,0);
   f.record=Object.assign({},f.record,{items:[]});compare(f.selectedUrl,"");verify(!f.activeFocus);
 }
 function test_minimalTitleIsCenteredWithoutButtons() {
   var f=make("none");
   var buttons=findChild(f,"titleButtons"),title=findChild(f,"titleText");
   verify(buttons.visible);compare(title.horizontalAlignment,Text.AlignLeft);
   f.record=Object.assign({},f.record,{titleCentered:true,titleButtons:false});wait(20);
   verify(!buttons.visible);compare(title.horizontalAlignment,Text.AlignHCenter);
   compare(title.x+title.width/2,f.width/2);
 }
 function test_centredTitleWithButtons() {
   var f=make("none");
   var buttons=findChild(f,"titleButtons"),title=findChild(f,"titleText");
   f.record=Object.assign({},f.record,{titleCentered:true,titleButtons:true});wait(20);
   verify(buttons.visible);compare(title.horizontalAlignment,Text.AlignHCenter);
   compare(title.x+title.width/2,f.width/2);                // centred on the whole bar
   verify(title.x+title.width<=buttons.x+1);               // and never under the buttons
 }
 function test_leftTitleWithoutButtons() {
   var f=make("none");
   var buttons=findChild(f,"titleButtons"),title=findChild(f,"titleText");
   f.record=Object.assign({},f.record,{titleCentered:false,titleButtons:false});wait(20);
   verify(!buttons.visible);compare(title.horizontalAlignment,Text.AlignLeft);
   verify(title.width>=f.width-30);                         // uses the room the buttons left
 }
 function test_hoveringTitleButtonsKeepsFenceOpen() {
   // Live bug: hovering a title-bar button made an edge fence hide/show on loop.
   var f=make("top");mouseMove(test,500,400);f.hideNow();wait(100);
   mouseMove(f,f.width/2,4);tryCompare(f,"shown",true);tryCompare(f,"progress",1);
   var buttons=findChild(f,"titleButtons");
   for(var i=0;i<buttons.children.length;i++){
     var b=buttons.children[i];if(!b.visible||b.width===0)continue;
     b.hoverEnabled=true; // as on a real desktop; offscreen has no hover effects
     var p=b.mapToItem(f,b.width/2,b.height/2);
     mouseMove(f,p.x,p.y);wait(fake.settings.hideDelay*3);
     verify(f.shown,"hid while hovering button "+i);
   }
   mouseMove(f,20,18);wait(fake.settings.hideDelay*3);verify(f.shown);
   // A menu/dialog closing (busy ends) while the pointer is still over it keeps it open.
   f.record=Object.assign({},f.record,{busy:true});wait(20);
   f.record=Object.assign({},f.record,{busy:false});wait(fake.settings.hideDelay*3);verify(f.shown);
   mouseMove(test,500,480);tryCompare(f,"shown",false);
   // Hidden: only the edge bar reveals it, not the empty area it covered.
   mouseMove(f,20,150);wait(fake.settings.hideDelay*2);verify(!f.shown);
   mouseMove(f,f.width/2,3);tryCompare(f,"shown",true);
 }
 function folderFence(extra) {
   var f=make("none"),calls=[];
   f.backend=({settings:fake.settings,
     activateItem:function(id,url){calls.push(["activate",url]);},openItem:function(url){calls.push(["open",url]);},
     BrowseFolder:function(id,url){calls.push(["browse",url]);return true;},FolderUp:function(id){calls.push(["up"]);return true;},
     folderItemMenu:function(id,url,x,y){calls.push(["menu",url]);},itemMenu:function(){calls.push(["shortcut-menu"]);},
     startFolderItemDrag:function(id,url){calls.push(["drag",url]);},startItemDrag:function(){calls.push(["shortcut-drag"]);},
     folderTransfer:function(id,urls,action){calls.push([action,urls]);return urls.length;},AddUrls:function(){calls.push(["add"]);return 1;},
     TransferDraggedItem:function(){calls.push(["transfer"]);return true;}});
   f.record=Object.assign({},f.record,{folder:"file:///home/test/Tools",folderMissing:false,
     crumbs:[{name:"Tools",url:"file:///home/test/Tools"},{name:"Sub",url:"file:///home/test/Tools/Sub"}],
     items:[{name:"inner.txt",url:"file:///home/test/Tools/Sub/inner.txt",icon:"text-plain",exists:true,directory:false}]},extra||{});
   wait(50);
   return {fence:f,calls:calls};
 }
 function test_folderFencePathBar() {
   var t=folderFence(),f=t.fence;
   var bar=findChild(f,"pathBar");verify(bar.visible);
   var crumbs=findChild(f,"crumbRepeater");compare(crumbs.count,2);
   mouseClick(crumbs.itemAt(0));compare(t.calls,[["browse","file:///home/test/Tools"]]);
   mouseClick(findChild(f,"pathBack"));compare(t.calls[1],["up"]);
   var scroll=findChild(f,"itemScroll");verify(scroll.y>=bar.y+bar.height);   // items sit below the path bar
   f.record=Object.assign({},f.record,{crumbs:[{name:"Tools",url:"file:///home/test/Tools"}]});wait(20);
   verify(!findChild(f,"pathBack").enabled);                                 // nothing above the top
   f.record=Object.assign({},f.record,{folder:"",crumbs:[]});wait(20);
   verify(!findChild(f,"pathBar").visible);                                  // shortcut fences: no path bar
 }
 function test_folderFenceItems() {
   var t=folderFence(),f=t.fence,area=findChild(f,"fenceItemMouse");
   mouseDoubleClickSequence(area,15,15);compare(t.calls,[["activate","file:///home/test/Tools/Sub/inner.txt"]]);
   mouseClick(area,15,15,Qt.RightButton);compare(t.calls[1],["menu","file:///home/test/Tools/Sub/inner.txt"]);
   mousePress(area,15,15);mouseMove(area,45,15);mouseMove(area,60,15);mouseRelease(area,60,15);
   compare(t.calls[2],["drag","file:///home/test/Tools/Sub/inner.txt"]);compare(t.calls.length,3);
   f.forceActiveFocus();f.selectIndex(0);keyClick(Qt.Key_Return);compare(t.calls[3],["activate","file:///home/test/Tools/Sub/inner.txt"]);
 }
 function test_folderFenceDropAsksWhatToDo() {
   var t=folderFence(),f=t.fence;
   // Even a drag from another fence: the files are real, so ask Move/Copy/Link.
   var event={hasUrls:true,supportedActions:Qt.CopyAction|Qt.MoveAction|Qt.LinkAction,urls:["file:///home/test/a.txt"],
     formats:["application/x-sector-fence-item","text/uri-list"],getDataAsString:function(){return "token";},accepted:true,accept:function(a){this.action=a;}};
   f.acceptDrag(event);compare(event.action,Qt.CopyAction);   // while dragging, too
   event.action=undefined;f.completeDrop(event);
   compare(event.action,Qt.CopyAction);   // the source never deletes; the chooser decides
   // The choice is drawn inside the fence (a Wayland popup can't open before
   // the fence has had input, e.g. right after a drag from the desktop).
   var chooser=findChild(f,"dropChooser");verify(chooser.visible);compare(t.calls,[]);
   mouseClick(findChild(f,"dropMove"));
   compare(t.calls,[["move",["file:///home/test/a.txt"]]]);verify(!chooser.visible);
   // Each choice, and Cancel does nothing.
   for(var pick of [["dropCopy","copy"],["dropLink","link"],["dropCancel",null]]) {
     t.calls.length=0;f.acceptDrag(event);f.completeDrop(event);verify(chooser.visible);
     mouseClick(findChild(f,pick[0]));verify(!chooser.visible);
     compare(t.calls,pick[1]?[[pick[1],["file:///home/test/a.txt"]]]:[]);
   }
   // Escape cancels too.
   t.calls.length=0;f.acceptDrag(event);f.completeDrop(event);verify(chooser.visible);
   keyClick(Qt.Key_Escape);verify(!chooser.visible);compare(t.calls,[]);
   // Clicking elsewhere in the fence cancels; the fence stays open while asking.
   f.acceptDrag(event);f.completeDrop(event);verify(f.busy);
   mouseClick(f,5,f.height-5);verify(!chooser.visible);compare(t.calls,[]);verify(!f.busy);
 }
 function test_folderFenceMessages() {
   var t=folderFence({items:[]}),f=t.fence,msg=findChild(f,"emptyMessage");
   verify(msg.visible);verify(msg.text.indexOf("empty")>=0);
   f.record=Object.assign({},f.record,{folderMissing:true});wait(20);
   verify(msg.text.indexOf("does not exist")>=0);verify(msg.text.indexOf("/home/test/Tools")>=0);
 }
 function test_desktopDragUsesTheDraggedEntryNotTheLinkTarget() {
   // Folder View drags a desktop symlink with its *target* in text/uri-list and
   // the dragged entry (desktop:/name) in application/x-kde4-urilist.
   var f=make("none");var saved=null,asked=null;
   f.backend=({settings:fake.settings,
     droppedUrls:function(kde,urls){asked=[kde,urls];return ["file:///home/test/Desktop/pog.AppImage"];},
     AddUrls:function(id,urls){saved=urls.slice();return urls.length;}});
   var event={hasUrls:true,urls:["file:///home/test/Applications/pog-real.AppImage"],supportedActions:Qt.CopyAction,
     formats:["text/uri-list","application/x-kde4-urilist"],
     getDataAsString:function(format){return format==="application/x-kde4-urilist"?"desktop:/pog.AppImage\r\n":"";},accept:function(){}};
   f.acceptDrag(event);f.completeDrop(event);
   compare(asked[0],"desktop:/pog.AppImage\r\n");compare(asked[1],["file:///home/test/Applications/pog-real.AppImage"]);
   compare(saved,["file:///home/test/Desktop/pog.AppImage"]);
 }
 function test_iconSizeFromRecord() {
   var f=make("none");
   f.record=Object.assign({},f.record,{iconSize:96,items:[{name:"a.txt",url:"file:///a.txt",icon:"text-plain",exists:true}]});wait(50);
   var icon=findChild(f,"itemIcon");compare(icon.width,96);compare(icon.height,96);
   var tile=findChild(f,"itemTile");verify(tile.width>=96+20);              // room for the label, like Folder View
   f.record=Object.assign({},f.record,{iconSize:32});wait(50);
   icon=findChild(f,"itemIcon");compare(icon.width,32);
   tile=findChild(f,"itemTile");verify(tile.width<96+20);
 }
 function test_hiddenTitleTab_data() { return [{tag:"left",edge:"left"},{tag:"right",edge:"right"},{tag:"top",edge:"top"},{tag:"bottom",edge:"bottom"}]; }
 function test_hiddenTitleTab(d) {
   var f=make(d.edge);mouseMove(test,500,400);f.hideNow();wait(100);
   var plain=f.visibleRect();
   f.record=Object.assign({},f.record,{hiddenTitle:true});wait(100);
   var r=f.visibleRect(),label=findChild(f,"handleTitle");
   verify(label.visible);compare(label.text,"Test");
   var vertical=d.edge==="left"||d.edge==="right";
   verify((vertical?r.width:r.height)>=20);
   verify((vertical?r.height:r.width)>=label.implicitWidth);
   // The name tab spans the fence's whole edge, not just the title.
   compare(vertical?r.height:r.width,vertical?f.height:f.width);
   compare(vertical?r.y:r.x,0);
   if(d.edge==="right")compare(r.x+r.width,f.width);
   if(d.edge==="bottom")compare(r.y+r.height,f.height);
   if(d.edge==="left")compare(r.x,0);
   if(d.edge==="top")compare(r.y,0);
   f.record=Object.assign({},f.record,{hiddenTitle:false});wait(100);
   compare(f.visibleRect(),plain);verify(!label.visible);
 }
 function test_hiddenOpacity() {
   var f=make("top");mouseMove(test,500,400);f.hideNow();wait(100);
   var bar=findChild(f,"edgeHandle"),label=findChild(f,"handleTitle");
   compare(bar.color.a,1);                       // missing value: solid, as before
   f.record=Object.assign({},f.record,{hiddenOpacity:0.4,hiddenTitle:true});wait(50);
   fuzzyCompare(bar.color.a,0.4,0.01);
   compare(bar.opacity,1);compare(label.opacity,1); // the name stays readable
   verify(label.color.a>0.99);
   f.record=Object.assign({},f.record,{hiddenTitleOpacity:0.7});wait(50);
   fuzzyCompare(label.opacity,0.7,0.01);                // the name has its own setting
   fuzzyCompare(bar.color.a,0.4,0.01);
 }
 function test_rightClickOpensFenceMenu() {
   var f=make("none"),menus=[],settings=0;
   f.backend=({settings:fake.settings,fenceMenu:function(id,x,y){menus.push(id);},openFenceSettings:function(){settings++;}});
   mouseClick(f,40,18,Qt.RightButton);
   mouseClick(f,160,150,Qt.RightButton);
   compare(menus,["one","one"]);compare(settings,0);
   f.record=Object.assign({},f.record,{titleCentered:true,titleButtons:false});wait(20);
   mouseClick(f,300,18,Qt.RightButton);compare(menus.length,3);
 }
}
